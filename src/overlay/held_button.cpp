#include "held_button.hpp"

#include "gamepad_navigation.hpp"

namespace vkBasalt
{
    GamepadState HeldButton::update(const GamepadState& gamepad)
    {
        // With different buttons, it's the start of a shortcut like L2+R2+L3+R3
        isActive       = (gamepad.buttons & ~otherButtons) == button;
        pressedButtons = isActive ? gamepad.buttons & ~lastButtons & otherButtons : 0;
        lastButtons    = gamepad.buttons;

        // What's still held after the button was released mustn't go to ImGui
        const bool isStickUsed = getStickStrength(gamepad.stickX) > 0.0f || getStickStrength(gamepad.stickY) > 0.0f;
        ignoredButtons         = gamepad.buttons & (isActive ? otherButtons : ignoredButtons);
        isStickIgnored         = isActive || (isStickIgnored && isStickUsed);
        return {gamepad.isConnected, gamepad.buttons & ~ignoredButtons, isStickIgnored ? 0.0f : gamepad.stickX, isStickIgnored ? 0.0f : gamepad.stickY};
    }
} // namespace vkBasalt
