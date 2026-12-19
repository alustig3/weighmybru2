#include "BoardConfig.h"
#include "TouchSensor.h"
#include "Scale.h"
#include "Display.h"
#include "FlowRate.h"
#include "WiFiManager.h"

TouchSensor::TouchSensor(uint8_t touchPin, Scale* scale) 
    : touchPin(touchPin), scalePtr(scale), displayPtr(nullptr), flowRatePtr(nullptr), touchThreshold(30000), 
      lastTouchState(false), lastTouchTime(0), touchStartTime(0), debounceDelay(200),
      longPressDetected(false), delayedTarePending(false), delayedTareTime(0) {
}

void TouchSensor::begin() {
    pinMode(touchPin, BUTTON_INPUT_MODE);
}

void TouchSensor::update() {
    bool currentTouchState = isTouched();
    unsigned long currentTime = millis();
    
    // Check for touch state change with debouncing
    if (currentTouchState != lastTouchState) {
        if (currentTime - lastTouchTime > debounceDelay) {
            if (currentTouchState) {
                // Touch started - record start time
                touchStartTime = currentTime;
                longPressDetected = false;
                Serial.println("Touch started");
            } else {
                // Touch ended
                unsigned long pressDuration = currentTime - touchStartTime;
                
                if (!longPressDetected) {
                    if (pressDuration >= WIFI_TOGGLE_DURATION) {
                        // Very long press (5+ seconds) - WiFi toggle
                        handleWiFiToggle();
                        Serial.println("Very long press detected - WiFi toggle");
                    } else if (pressDuration >= 500) {
                        // Medium press (500ms+) - Status page toggle
                        handleStatusPageToggle();
                        Serial.println("Medium press detected - status page toggle");
                    } else {
                        // Short press - Tare
                        scheduleDelayedTare();
                        Serial.println("Short press detected - tare");
                    }
                }
                longPressDetected = false;
                Serial.println("Touch ended");
            }
            lastTouchState = currentTouchState;
            lastTouchTime = currentTime;
        }
    }
    
    // Check for very long press (WiFi toggle) while touch is still active
    if (currentTouchState && !longPressDetected && touchStartTime > 0) {
        if (currentTime - touchStartTime >= WIFI_TOGGLE_DURATION) {
            longPressDetected = true;
            handleWiFiToggle();
            Serial.println("Very long press detected (during hold) - WiFi toggle");
        }
    }
    
    // Check for pending delayed tare
    checkDelayedTare();
}

void TouchSensor::setTouchThreshold(uint16_t threshold) {
    touchThreshold = threshold;
    Serial.println("Touch threshold set to: " + String(touchThreshold));
}

uint16_t TouchSensor::getTouchValue() {
    return isTouched() ? 1 : 0;
}

bool TouchSensor::isTouched() {
    return digitalRead(touchPin) == BUTTON_PRESSED_LEVEL;
}

void TouchSensor::setDisplay(Display* display) {
    displayPtr = display;
}

void TouchSensor::setFlowRate(FlowRate* flowRate) {
    flowRatePtr = flowRate;
}

void TouchSensor::handleTouch() {
    if (scalePtr != nullptr) {
        Serial.println("Touch detected! Taring scale...");
        
        // Show tare message on display if available
        if (displayPtr != nullptr) {
            displayPtr->showTaringMessage();
        }
        
        scalePtr->tare();
        Serial.println("Scale tared successfully");
        
        // Reset timer when manual tare is pressed
        if (displayPtr != nullptr) {
            displayPtr->resetTimer();
            Serial.println("Timer reset with manual tare");
        }
        
        // Reset flow rate averaging for fresh brew
        if (flowRatePtr != nullptr) {
            flowRatePtr->resetTimerAveraging();
            Serial.println("Flow rate averaging reset for fresh brew");
        }
        
        // Show completion message on display if available
        if (displayPtr != nullptr) {
            displayPtr->showTaredMessage();
        }
    } else {
        Serial.println("Error: Scale pointer is null");
    }
}

void TouchSensor::scheduleDelayedTare() {
    Serial.println("Touch detected - showing taring message immediately");
    
    // Show taring message immediately for better user feedback
    if (displayPtr != nullptr) {
        displayPtr->showTaringMessage();
        Serial.println("Taring message displayed");
    }
    
    Serial.println("Scheduling delayed tare in 1.5 seconds...");
    delayedTarePending = true;
    delayedTareTime = millis() + TARE_DELAY;
}

void TouchSensor::checkDelayedTare() {
    if (delayedTarePending && millis() >= delayedTareTime) {
        Serial.println("Executing delayed tare operation");
        delayedTarePending = false;
        
        // Perform the actual tare operation without showing message again
        if (scalePtr != nullptr) {
            scalePtr->tare();
            Serial.println("Scale tared successfully");
            
            // Reset timer when manual tare is pressed
            if (displayPtr != nullptr) {
                displayPtr->resetTimer();
                Serial.println("Timer reset with manual tare");
            }
            
            // Reset flow rate averaging for fresh brew
            if (flowRatePtr != nullptr) {
                flowRatePtr->resetTimerAveraging();
                Serial.println("Flow rate averaging reset for fresh brew");
            }
            
            // Show completion message on display if available
            if (displayPtr != nullptr) {
                displayPtr->showTaredMessage();
            }
        } else {
            Serial.println("Error: Scale pointer is null");
        }
    }
}

void TouchSensor::handleStatusPageToggle() {
    Serial.println("Medium press detected - toggling status page");
    
    if (displayPtr != nullptr) {
        displayPtr->toggleStatusPage();
    } else {
        Serial.println("Error: Display pointer is null");
    }
}

void TouchSensor::handleWiFiToggle() {
    Serial.println("Long press detected - toggling WiFi power");
    
    // Toggle WiFi power state
    toggleWiFi();
    
    // Show feedback on display
    if (displayPtr != nullptr) {
        // Show WiFi status using the same format as WeighMyBru Ready
        bool enabled = isWiFiEnabled();
        displayPtr->showWiFiStatusMessage(enabled);
        Serial.printf("WiFi toggled: %s\n", enabled ? "ON" : "OFF");
    } else {
        Serial.println("Error: Display pointer is null");
    }
}
