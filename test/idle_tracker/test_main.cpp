#include "IdleTracker.h"
#include <assert.h>

int main() {
    IdleTracker idle;
    assert(!idle.dimDue(300000));
    assert(!idle.sleepDue(300000, 300));

    idle.sample(100, 20.0f, 1.0f);
    assert(!idle.dimDue(30099));
    assert(idle.dimDue(30100));
    // Moving a few tenths brightens the OLED but doesn't restart the 1g idle window.
    idle.sample(30100, 20.3f, 1.0f);
    assert(!idle.dimDue(30100));
    idle.sample(60000, 21.0f, 1.0f);
    assert(!idle.sleepDue(300099, 300));
    assert(idle.sleepDue(300100, 300));
    // Cumulative changes count even if each adjacent reading differs by <1g.
    idle.sample(300101, 21.1f, 1.0f);
    assert(!idle.sleepDue(300101, 300));
    idle.sample(300102, 10.0f, 1.0f);
    assert(!idle.sleepDue(600101, 300));
    assert(idle.sleepDue(600102, 300));

    idle.reset();
    assert(!idle.sleepDue(800000, 10));
    assert(!idle.dimDue(800000));
    idle.sample(UINT32_MAX - 4999, 12.0f, 0.0f);
    assert(!idle.sleepDue(4999, 10));
    assert(idle.sleepDue(5000, 10));
    assert(idle.dimDue(25000));
    idle.sample(25000, 12.01f, 0.0f);
    assert(!idle.sleepDue(25001, 10));
}
