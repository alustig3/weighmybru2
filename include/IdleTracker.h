#pragma once

#include <math.h>
#include <stdint.h>

// Track display activity separately from slow drift. Small additions can
// brighten the display without indefinitely postponing sleep on a noisy cell.
class IdleTracker {
public:
    void reset() { initialized = false; }

    void sample(uint32_t now, float weight, float drift) {
        if (!initialized || fabsf(weight - sleepWeight) > drift) {
            sleepWeight = weight;
            sleepStart = now;
        }
        if (!initialized || fabsf(weight - displayWeight) >= 0.2f) {
            displayWeight = weight;
            displayStart = now;
        }
        initialized = true;
    }

    bool dimDue(uint32_t now) const {
        return initialized && now - displayStart >= 30000;
    }

    bool sleepDue(uint32_t now, int seconds) const {
        return initialized && seconds > 0 && (now - sleepStart) / 1000 >= uint32_t(seconds);
    }

private:
    bool initialized = false;
    float sleepWeight = 0;
    float displayWeight = 0;
    uint32_t sleepStart = 0;
    uint32_t displayStart = 0;
};
