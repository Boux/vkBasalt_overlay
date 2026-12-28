#pragma once

#include <cstdint>

#include "mouse_input.hpp"

namespace vkBasalt
{
    // Call at startup and when the setting changes
    void initInputBlocker(bool enabled);

    // Call every frame while the overlay is open. window is the focused game window, 0 if the game isn't focused.
    // The mouse is captured until the window is 0, loses the focus, or no call arrives for a second.
    // While typing, keys don't reach the game either.
    void blockInput(uint32_t window, bool typing);
    void unblockInput();

    // The cursor doesn't move while the mouse is captured, so the overlay needs the position from here.
    // Returns false if the mouse isn't captured.
    bool getCapturedMouseState(MouseState& state);
} // namespace vkBasalt
