#include "TareButton.h"
#include <assert.h>

using Action = TareButton::Action;

int main() {
    TareButton button;
    assert(button.update(true, 100) == Action::None);
    assert(button.update(false, 105) == Action::None);
    assert(button.isPressed());
    assert(button.update(false, 180) == Action::None);
    assert(button.isPending());
    assert(button.update(false, 530) == Action::None);
    assert(button.update(false, 531) == Action::ShowTaring);
    assert(button.update(false, 1679) == Action::None);
    assert(button.update(false, 1680) == Action::Tare);
    assert(!button.isPending());

    // Second press starts inside the window but ends outside it.
    assert(button.update(true, 2000) == Action::None);
    assert(button.update(false, 2080) == Action::None);
    assert(button.update(true, 2430) == Action::None);
    assert(button.update(true, 2440) == Action::None);
    assert(button.update(false, 2500) == Action::ToggleStatus);
    assert(!button.isPending());
    assert(button.update(false, 4100) == Action::None);

    // The status page stays open until a single B release, with no delayed tare.
    assert(button.update(false, 15000, true) == Action::None);
    assert(button.update(true, 15100, true) == Action::None);
    assert(button.update(false, 15180, true) == Action::ToggleStatus);
    assert(!button.isPending());
    assert(button.update(false, 17000) == Action::None);

    assert(button.update(true, 17200) == Action::None);
    assert(button.update(true, 22200) == Action::None);
    assert(button.update(false, 22300) == Action::None);
    assert(!button.isPending());

    // A quick double-click across millis() rollover.
    assert(button.update(true, UINT32_MAX - 150) == Action::None);
    assert(button.update(false, UINT32_MAX - 60) == Action::None);
    assert(button.update(true, 20) == Action::None);
    assert(button.update(false, 80) == Action::ToggleStatus);
}
