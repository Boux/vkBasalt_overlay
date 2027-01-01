#pragma once

#include "gamepad_state.hpp"

#include <string>
#include <vector>

namespace vkBasalt
{
    // Once per frame, before the other functions. Finds gamepads that were plugged in
    void updateGamepads();

    bool areButtonsHeld(GamepadButtons buttons);

    // All gamepads together
    GamepadState getGamepadState();

    // Their files in /dev/input. With Steam Input, it's only Steam's own gamepad
    std::vector<std::string> getUsedGamepads();
} // namespace vkBasalt
