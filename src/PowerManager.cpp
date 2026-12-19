#include "PowerManager.h"
#include "Display.h"
#include "WiFiManager.h"
#include "BoardConfig.h"
#include <driver/rtc_io.h>

// EXT0 is level-triggered. If the button is still held at shutdown,
// wake once on release only to re-arm for a new press.
static RTC_DATA_ATTR bool waitingForRelease = false;

PowerManager::PowerManager(uint8_t sleepTouchPin, Display* display) 
    : sleepTouchPin(sleepTouchPin), displayPtr(display), sleepTouchThreshold(0),
      lastSleepTouchState(false), lastSleepTouchTime(0), touchStartTime(0),
      debounceDelay(200), sleepCountdownStart(0), sleepCountdownActive(false),
      longPressDetected(false), cancelledRecently(false), cancelTime(0),
      lastTimerControlTime(0),
      _autoSleepEnabled(false), _autoSleepTime(300), _autoSleepDrift(1.0f) {
}

void PowerManager::begin() {
    Preferences prefs;
    if (prefs.begin("timer", true)) {
        const unsigned tenths = prefs.getUInt("startTenths", 20);
        if (tenths >= 1 && tenths <= 10000) timerTrigger.setThreshold(tenths / 10.0f);
        prefs.end();
    }
    rtc_gpio_deinit((gpio_num_t)sleepTouchPin);
    pinMode(sleepTouchPin, BUTTON_INPUT_MODE);
    if (esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_EXT0) {
        if (waitingForRelease) {
            delay(30); // Debounce before re-arming. Keep the HX711 held off.
            sleepUntilButtonChange();
        }
        ignoreWakePress = true;
    }
}

void PowerManager::update(bool tarePressed) {
    bool currentSleepTouchState = isSleepTouchPressed();
    if (ignoreWakePress) {
        ignoreWakePress = currentSleepTouchState;
        currentSleepTouchState = false;
    }
    unsigned long currentTime = millis();
    if (activityPending.exchange(false) || tarePressed || currentSleepTouchState ||
        (displayPtr && (displayPtr->isTimerRunning() || displayPtr->isStatusPageActive()))) {
        idle.reset();
    }
    if (autoCountdown && (!_autoSleepEnabled || !idle.sleepDue(currentTime, _autoSleepTime))) {
        sleepCountdownActive = false;
        autoCountdown = false;
        if (displayPtr) displayPtr->showSleepCancelledMessage();
        // A press cancelling automatic sleep must not also start the timer.
        if (currentSleepTouchState) ignoreWakePress = true;
        currentSleepTouchState = false;
    }
    if (displayPtr) displayPtr->setIdleDimmed(!sleepCountdownActive && idle.dimDue(currentTime));

    // Clear recent cancellation flag after 1 second
    if (cancelledRecently && (currentTime - cancelTime) > 1000) {
        cancelledRecently = false;
    }
    
    // Handle sleep countdown
    if (sleepCountdownActive) {
        unsigned long elapsed = currentTime - sleepCountdownStart;
        
        if (elapsed < 4000) { // Total 4 seconds: 1 sec message + 3 sec countdown
            // Show countdown every second, but only after the initial message has been shown
            if (elapsed > 1500) { // Start countdown after 1.5 seconds
                int countdownElapsed = (elapsed - 1500) / 1000; // Countdown time since 1.5s mark
                int remainingSeconds = 3 - countdownElapsed;
                
                if (remainingSeconds > 0 && (elapsed - 1500) % 1000 < 100) {
                    showSleepCountdown(remainingSeconds);
                }
            }
        } else {
            // Countdown finished, go to sleep
            enterDeepSleep();
        }
    }
    
    // Handle touch state changes with long press detection
    if (currentSleepTouchState != lastSleepTouchState) {
        if (currentTime - lastSleepTouchTime > debounceDelay) {
            if (currentSleepTouchState) {
                // Touch started
                if (sleepCountdownActive) {
                    // Touch during countdown - cancel sleep
                    sleepCountdownActive = false;
                    longPressDetected = false;
                    cancelledRecently = true;
                    cancelTime = currentTime;
                    Serial.println("Sleep cancelled - touch pressed during countdown");
                    if (displayPtr != nullptr) {
                        displayPtr->showSleepCancelledMessage();
                    }
                } else if (displayPtr && displayPtr->isStatusPageActive()) {
                    // Consume the whole press, even if B closes the page before release.
                    longPressDetected = true;
                    toggleWiFi();
                    displayPtr->showWiFiStatusMessage(isWiFiEnabled());
                } else if (!cancelledRecently) {
                    // Handle timer control
                    touchStartTime = currentTime;
                    longPressDetected = false;
                    Serial.println("Timer control touch started");
                }
            } else {
                // Touch ended
                if (!sleepCountdownActive && !longPressDetected && !cancelledRecently) {
                    // Handle timer control
                    Serial.println("Timer control executed");
                    handleTimerControl();
                }
                // Don't reset longPressDetected here if countdown is active
                if (!sleepCountdownActive) {
                    longPressDetected = false;
                }
            }
            lastSleepTouchState = currentSleepTouchState;
            lastSleepTouchTime = currentTime;
        }
    }
    
    // Check for long press (1 second) for sleep functionality
    if (currentSleepTouchState && lastSleepTouchState && !longPressDetected && !sleepCountdownActive && !cancelledRecently) {
        if (currentTime - touchStartTime >= 1000) {
            longPressDetected = true;
            Serial.println("Sleep control executed");
            handleSleepTouch();
        }
    }

    if (_autoSleepEnabled && !sleepCountdownActive && idle.sleepDue(currentTime, _autoSleepTime)) {
        Serial.println("Auto-sleep: idle timeout reached");
        autoCountdown = true;
        handleSleepTouch();
    }
}

void PowerManager::enterDeepSleep(bool showMessage) {
    Serial.println("Entering deep sleep mode...");
    
    if (displayPtr && displayPtr->isConnected()) {
        if (showMessage) {
            displayPtr->clearMessageState(); // Clear countdown message state
            displayPtr->showGoingToSleepMessage();
            delay(2000);
        }
        displayPtr->powerOff();   // Panel + charge pump off, not just blank pixels
    }

    if (beforeSleep) beforeSleep();

    // GPIO6 is RTC-capable on the S3. Hold only PD_SCK, leaving other
    // digital pads free to power down. The bridge also shuts down if its
    // excitation is supplied by the HX711 regulator.
    const auto clock = (gpio_num_t)HX711_CLOCK_PIN;
    ESP_ERROR_CHECK(rtc_gpio_init(clock));
    ESP_ERROR_CHECK(rtc_gpio_set_direction(clock, RTC_GPIO_MODE_OUTPUT_ONLY));
    ESP_ERROR_CHECK(rtc_gpio_set_level(clock, 1));
    delayMicroseconds(100); // HX711 requires >60 us
    ESP_ERROR_CHECK(rtc_gpio_hold_en(clock));
    sleepUntilButtonChange();
}

void PowerManager::sleepUntilButtonChange() {
    const auto pin = (gpio_num_t)sleepTouchPin;
    waitingForRelease = isSleepTouchPressed();
    // Keep the button biased to its idle level while the digital GPIO is off.
    if (BUTTON_PRESSED_LEVEL == LOW) {
        ESP_ERROR_CHECK(rtc_gpio_pulldown_dis(pin));
        ESP_ERROR_CHECK(rtc_gpio_pullup_en(pin));
    } else {
        ESP_ERROR_CHECK(rtc_gpio_pullup_dis(pin));
        ESP_ERROR_CHECK(rtc_gpio_pulldown_en(pin));
    }
    const int wakeLevel = waitingForRelease ? !BUTTON_PRESSED_LEVEL : BUTTON_PRESSED_LEVEL;
    ESP_ERROR_CHECK(esp_sleep_enable_ext0_wakeup(pin, wakeLevel));
    Serial.printf("Deep sleep: GPIO%d wake on %s\n", sleepTouchPin,
                  waitingForRelease ? "release" : "press");
    Serial.flush();
    esp_deep_sleep_start();
}

void PowerManager::setSleepTouchThreshold(uint16_t threshold) {
    sleepTouchThreshold = threshold;
    Serial.println("Sleep touch threshold set to: " + String(sleepTouchThreshold));
}

bool PowerManager::isSleepTouchPressed() {
    return digitalRead(sleepTouchPin) == BUTTON_PRESSED_LEVEL;
}

void PowerManager::setDisplay(Display* display) {
    displayPtr = display;
}

void PowerManager::handleSleepTouch() {
    sleepCountdownActive = true;
    sleepCountdownStart = millis();
    if (displayPtr != nullptr) {
        displayPtr->setIdleDimmed(false);
        displayPtr->showSleepMessage();
    }
}

void PowerManager::showSleepCountdown(int seconds) {
    if (displayPtr != nullptr) {
        displayPtr->showSleepCountdown(seconds);
    }
}

void PowerManager::handleTimerControl() {
    if (displayPtr == nullptr) return;
    
    // Prevent rapid successive timer control actions (minimum 300ms between actions)
    unsigned long currentTime = millis();
    if (currentTime - lastTimerControlTime < 300) {
        Serial.println("Timer control ignored - too soon after last action");
        return;
    }
    
    lastTimerControlTime = currentTime;
    Serial.println("Timer control triggered");
    
    // Use the same timer state as tare, Bluetooth, the web UI and auto-start.
    if (displayPtr->isTimerIdle()) {
        displayPtr->startTimer();
        Serial.println("Timer started");
        if (_relayOnCb) _relayOnCb();
    } else if (displayPtr->isTimerRunning()) {
        displayPtr->stopTimer();
        Serial.println("Timer stopped/paused");
        if (_relayOffCb) _relayOffCb();
    } else {
        displayPtr->resetTimer();
        Serial.println("Timer reset");
        if (_relayOffCb) _relayOffCb();
    }
}

bool PowerManager::saveTimerThreshold(unsigned tenths) {
    if (tenths < 1 || tenths > 10000) return false;
    Preferences prefs;
    if (!prefs.begin("timer", false)) return false;
    const bool saved = prefs.putUInt("startTenths", tenths) == sizeof(uint32_t);
    prefs.end();
    if (saved) timerTrigger.setThreshold(tenths / 10.0f);
    return saved;
}

void PowerManager::notifyWeight(float weight, bool tarePending) {
    idle.sample(millis(), weight, _autoSleepDrift);

    const bool canStart = displayPtr && displayPtr->isTimerIdle() && !tarePending &&
                          !lastSleepTouchState && (!sleepCountdownActive || autoCountdown);
    if (timerTrigger.sample(weight, canStart)) {
        // Weight alone must never switch on a paired StopMyBru relay.
        displayPtr->startTimer();
        Serial.printf("Timer auto-started at %.2f g\n", weight);
    }
}

void PowerManager::loadAutoSleepSettings(bool defaultEnabled) {
    _autoSleepEnabled = defaultEnabled;
    Preferences prefs;
    if (prefs.begin("autosleep", true)) {
        _autoSleepEnabled = prefs.getBool("enabled",     defaultEnabled);
        _autoSleepTime    = prefs.getInt("timeToSleep",  300);
        _autoSleepDrift   = prefs.getFloat("driftIgnore", 1.0f);
        prefs.end();
    }
    Serial.printf("Auto-sleep loaded: enabled=%d, time=%ds, drift=%.1fg\n",
                  _autoSleepEnabled, _autoSleepTime, _autoSleepDrift);
}

void PowerManager::saveAutoSleepSettings() {
    notifyActivity();
    Preferences prefs;
    if (prefs.begin("autosleep", false)) {
        prefs.putBool("enabled",     _autoSleepEnabled);
        prefs.putInt("timeToSleep",  _autoSleepTime);
        prefs.putFloat("driftIgnore", _autoSleepDrift);
        prefs.end();
    }
    Serial.printf("Auto-sleep saved: enabled=%d, time=%ds, drift=%.1fg\n",
                  _autoSleepEnabled, _autoSleepTime, _autoSleepDrift);
}
