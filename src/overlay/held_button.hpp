#pragma once

#include "../gamepad/gamepad_state.hpp"

namespace vkBasalt
{
    // A button that gives other ones a second use while it's held
    class HeldButton
    {
    public:
        HeldButton(GamepadButtons button, GamepadButtons otherButtons) : button(button), otherButtons(otherButtons) {}

        // Before ImGui::NewFrame. Returns what ImGui should get
        GamepadState update(const GamepadState& gamepad);

        bool isHeld() const { return isActive; }

        // The other buttons that were pressed in this frame, while this one is held
        GamepadButtons getPressed() const { return pressedButtons; }

    private:
        GamepadButtons button;
        GamepadButtons otherButtons;
        GamepadButtons lastButtons    = 0;
        GamepadButtons pressedButtons = 0;
        GamepadButtons ignoredButtons = 0;
        bool           isActive       = false;
        bool           isStickIgnored = false;
    };
} // namespace vkBasalt
