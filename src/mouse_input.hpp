#ifndef MOUSE_INPUT_HPP_INCLUDED
#define MOUSE_INPUT_HPP_INCLUDED

#include <cstdint>

namespace vkBasalt
{
    struct MouseState
    {
        bool hasPosition = false;  // whether x and y are known
        int x = 0;
        int y = 0;
        bool leftButton = false;
        bool rightButton = false;
        bool middleButton = false;
        float scrollDelta = 0.0f;  // Positive = up, negative = down
    };

    // Scroll events are only collected while enabled
    void setMouseEventsEnabled(bool enabled);

    // The position is relative to window. Without a window (0) only the scroll events are read.
    MouseState getMouseState(uint32_t window);

} // namespace vkBasalt

#endif // MOUSE_INPUT_HPP_INCLUDED
