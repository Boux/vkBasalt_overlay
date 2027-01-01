#pragma once

#include <cstdint>
#include <string>

namespace vkBasalt
{
    // Several buttons, each one is a bit. The names are those of an Xbox gamepad, but L1 to R3 are the same everywhere
    using GamepadButtons = uint32_t;

    namespace GamepadButton
    {
        enum : GamepadButtons
        {
            A      = 1 << 0,
            B      = 1 << 1,
            X      = 1 << 2,
            Y      = 1 << 3,
            L1     = 1 << 4,
            R1     = 1 << 5,
            L2     = 1 << 6,
            R2     = 1 << 7,
            L3     = 1 << 8,
            R3     = 1 << 9,
            SELECT = 1 << 10,
            START  = 1 << 11,
            UP     = 1 << 12,
            DOWN   = 1 << 13,
            LEFT   = 1 << 14,
            RIGHT  = 1 << 15,
            DPAD   = UP | DOWN | LEFT | RIGHT,
        };
    }

    struct GamepadState
    {
        bool           isConnected = false;
        GamepadButtons buttons     = 0;  // That are held
        float          stickX      = 0.0f;  // The left stick, from -1 (left) to 1 (right)
        float          stickY      = 0.0f;  // From -1 (up) to 1 (down)
    };

    // Like "L1+R1+Start", or "None"
    std::string    getButtonNames(GamepadButtons buttons);
    GamepadButtons parseButtonNames(const std::string& names);
} // namespace vkBasalt
