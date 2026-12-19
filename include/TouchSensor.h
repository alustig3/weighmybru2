#ifndef TOUCHSENSOR_H
#define TOUCHSENSOR_H

#include <Arduino.h>
#include "TareButton.h"

class Scale; // Forward declaration
class Display; // Forward declaration
class FlowRate; // Forward declaration

class TouchSensor {
public:
    TouchSensor(uint8_t touchPin, Scale* scale);
    void begin();
    void update();
    void setTouchThreshold(uint16_t threshold);
    uint16_t getTouchValue();
    bool isTouched();
    bool isTarePending() const { return button.isPending(); }
    bool isPressed() const { return button.isPressed(); }
    void setDisplay(Display* display); // Set display reference
    void setFlowRate(FlowRate* flowRate); // Set flow rate reference
    
private:
    uint8_t touchPin;
    Scale* scalePtr;
    Display* displayPtr;
    FlowRate* flowRatePtr;
    uint16_t touchThreshold;
    TareButton button;
    void handleTouch();
};

#endif
