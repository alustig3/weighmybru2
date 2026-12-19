#ifndef POWERMANAGER_H
#define POWERMANAGER_H

#include <Arduino.h>
#include <esp_sleep.h>
#include <Preferences.h>
#include <functional>
#include <atomic>
#include "IdleTracker.h"
#include "TimerTrigger.h"

class Display; // Forward declaration

class PowerManager {
public:
    PowerManager(uint8_t sleepTouchPin, Display* display = nullptr);
    void begin();
    void update(bool tarePressed);
    void setBeforeSleepCallback(void (*cb)()) { beforeSleep = cb; }
    // BLE and web handlers may run on another task. Only the main loop touches the display.
    void notifyActivity() { activityPending = true; }
    void enterDeepSleep(bool showMessage = true);
    void setSleepTouchThreshold(uint16_t threshold);
    bool isSleepTouchPressed();
    void setDisplay(Display* display);
    
    // Timer control for TIME mode
    void handleTimerControl();

    // Register callbacks that fire when the timer starts or stops
    // Used by main.cpp to forward events to SmbComms without a hard dependency
    void setRelayOnCallback(std::function<void()> cb)  { _relayOnCb  = cb; }
    void setRelayOffCallback(std::function<void()> cb) { _relayOffCb = cb; }

    void notifyWeight(float weight, bool tarePending);
    float timerThreshold() const { return timerTrigger.threshold(); }
    bool saveTimerThreshold(unsigned tenths);

    // Auto-sleep feature
    void loadAutoSleepSettings(bool defaultEnabled);
    void saveAutoSleepSettings();
    void setAutoSleepEnabled(bool enabled) { _autoSleepEnabled = enabled; }
    void setAutoSleepTime(int seconds)     { _autoSleepTime    = seconds; }
    void setAutoSleepDrift(float grams)    { _autoSleepDrift   = grams;   }
    bool getAutoSleepEnabled() const       { return _autoSleepEnabled; }
    int  getAutoSleepTime()    const       { return _autoSleepTime;    }
    float getAutoSleepDrift()  const       { return _autoSleepDrift;   }
    
private:
    uint8_t sleepTouchPin;
    Display* displayPtr;
    uint16_t sleepTouchThreshold;
    bool lastSleepTouchState;
    unsigned long lastSleepTouchTime;
    unsigned long touchStartTime;
    unsigned long debounceDelay;
    unsigned long sleepCountdownStart;
    bool sleepCountdownActive;
    bool longPressDetected;
    bool cancelledRecently;
    unsigned long cancelTime;
    
    TimerTrigger timerTrigger;
    unsigned long lastTimerControlTime;
    
    void handleSleepTouch();
    void showSleepCountdown(int seconds);

    std::function<void()> _relayOnCb;
    std::function<void()> _relayOffCb;

    // Auto-sleep state
    bool          _autoSleepEnabled;
    int           _autoSleepTime;        // seconds before sleeping
    float         _autoSleepDrift;       // grams of drift to ignore
    IdleTracker idle;
    std::atomic<bool> activityPending{false};
    bool autoCountdown = false;
    bool ignoreWakePress = false;
    void (*beforeSleep)() = nullptr;
    void sleepUntilButtonChange();
};

#endif
