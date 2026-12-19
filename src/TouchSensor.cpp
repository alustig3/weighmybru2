#include "BoardConfig.h"
#include "TouchSensor.h"
#include "Scale.h"
#include "Display.h"
#include "FlowRate.h"

TouchSensor::TouchSensor(uint8_t touchPin, Scale* scale) 
    : touchPin(touchPin), scalePtr(scale), displayPtr(nullptr), flowRatePtr(nullptr), touchThreshold(30000) {
}

void TouchSensor::begin() {
    pinMode(touchPin, BUTTON_INPUT_MODE);
}

void TouchSensor::update() {
    switch (button.update(isTouched(), millis(), displayPtr && displayPtr->isStatusPageActive())) {
        case TareButton::Action::ToggleStatus:
            if (displayPtr) displayPtr->toggleStatusPage();
            break;
        case TareButton::Action::ShowTaring:
            // A single tap is confirmed. Reset before drawing the first tare frame.
            if (scalePtr && scalePtr->isHX711Connected()) {
                if (displayPtr) displayPtr->resetTimer();
                else if (flowRatePtr) flowRatePtr->resetTimerAveraging();
            }
            if (displayPtr) displayPtr->showTareBars();
            break;
        case TareButton::Action::Tare:
            handleTouch();
            break;
        case TareButton::Action::None:
            break;
    }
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
    if (!scalePtr || !scalePtr->isHX711Connected()) {
        if (displayPtr) {
            displayPtr->clearMessageState();
            displayPtr->showMessage("Tare failed: no HX711");
        }
        return;
    }
    scalePtr->tare();
    if (displayPtr) displayPtr->animateTareComplete();
}
