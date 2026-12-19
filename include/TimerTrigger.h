#pragma once

class TimerTrigger {
public:
    float threshold() const { return thresholdGrams; }

    // Changing the setting under load must not look like a new pour.
    void setThreshold(float grams) {
        thresholdGrams = grams;
        wasAbove = lastWeight > thresholdGrams;
    }

    // Consume every crossing, even while paused, so resetting under load
    // doesn't start a new timer until the weight falls and rises again.
    bool sample(float grams, bool canStart) {
        lastWeight = grams;
        const bool above = grams > thresholdGrams;
        const bool crossed = above && !wasAbove;
        wasAbove = above;
        return crossed && canStart;
    }

private:
    float thresholdGrams = 2.0f;
    float lastWeight = 0.0f;
    bool wasAbove = false;
};
