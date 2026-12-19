#include "TimerTrigger.h"
#include <assert.h>

int main() {
    TimerTrigger trigger;
    assert(!trigger.sample(-20.0f, true));
    assert(!trigger.sample(0.0f, true));
    assert(!trigger.sample(2.0f, true));
    assert(trigger.sample(2.01f, true));
    assert(!trigger.sample(20.0f, false));  // Running
    assert(!trigger.sample(20.0f, true));   // Reset while loaded

    assert(!trigger.sample(0.0f, false));
    assert(!trigger.sample(12.0f, false));  // Paused or pending tare
    assert(!trigger.sample(12.0f, true));
    assert(!trigger.sample(0.0f, true));    // Tared
    assert(trigger.sample(3.0f, true));
    assert(!trigger.sample(2.0f, true));
    assert(trigger.sample(2.1f, true));

    trigger.setThreshold(5.5f);
    assert(!trigger.sample(5.5f, true));
    assert(trigger.sample(5.6f, true));
    assert(!trigger.sample(0.8f, true));
    trigger.setThreshold(0.5f);
    assert(!trigger.sample(0.8f, true)); // Editing under load
    assert(!trigger.sample(0.5f, true));
    assert(trigger.sample(0.6f, true));
    assert(!trigger.sample(0.1f, true));
    assert(!trigger.sample(1.0f, false)); // Pending tare
    assert(!trigger.sample(1.0f, true));
}
