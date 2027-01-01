#pragma once

#include "gamepad_state.hpp"

namespace vkBasalt
{
    // Once per frame, before the other functions. Finds gamepads that were plugged in
    void updateGamepads();

    bool areButtonsHeld(GamepadButtons buttons);

    // All gamepads together
    GamepadState getGamepadState();
} // namespace vkBasalt
