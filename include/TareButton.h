#pragma once

#include <stdint.h>

class TareButton {
public:
    enum class Action { None, ShowTaring, Tare, ToggleStatus };

    Action update(bool down, uint32_t now, bool statusOpen = false) {
        if (down != pressed && now - lastChange >= debounceMs) {
            pressed = down;
            lastChange = now;
            if (down) {
                pressedAt = now;
                secondPress = waiting && now - releasedAt <= doubleClickMs;
            } else if (statusOpen || now - pressedAt < holdMs) {
                // Consume the exit release without arming a home-screen tare.
                if (statusOpen || secondPress) {
                    waiting = pending = false;
                    return Action::ToggleStatus;
                }
                releasedAt = now;
                waiting = true;
                pending = false;
            }
        }

        // Wait for the second tap before showing feedback, but count the
        // settling delay from the original release. A hold isn't a tap.
        if (waiting && now - releasedAt > doubleClickMs &&
            !(pressed && secondPress && now - pressedAt < holdMs)) {
            waiting = false;
            pending = true;
            return Action::ShowTaring;
        }
        if (pending && now - releasedAt >= tareDelayMs) {
            pending = false;
            return Action::Tare;
        }
        return Action::None;
    }

    bool isPressed() const { return pressed; }
    bool isPending() const { return waiting || pending; }

private:
    static constexpr uint32_t debounceMs = 30;
    static constexpr uint32_t doubleClickMs = 350;
    static constexpr uint32_t holdMs = 500;
    static constexpr uint32_t tareDelayMs = 1500;

    uint32_t lastChange = 0;
    uint32_t pressedAt = 0;
    uint32_t releasedAt = 0;
    bool pressed = false;
    bool secondPress = false;
    bool waiting = false;
    bool pending = false;
};
