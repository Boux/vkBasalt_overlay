#pragma once

#include "gamepad_state.hpp"

#include <memory>
#include <string>

#include <linux/input.h>

namespace vkBasalt
{
    // A gamepad that Linux knows. It's only asked what's held right now, so the game still gets all of its events
    class GamepadDevice
    {
    public:
        // fileName is the one in /dev/input. Returns nullptr if it isn't a gamepad or can't be opened (yet)
        static std::unique_ptr<GamepadDevice> open(const std::string& fileName);

        GamepadDevice(int fd, const std::string& fileName);
        GamepadDevice(const GamepadDevice&)            = delete;
        GamepadDevice& operator=(const GamepadDevice&) = delete;
        ~GamepadDevice();

        // Faster than getState
        bool areHeld(GamepadButtons buttons);

        GamepadState getState();

        const std::string& getFileName() const { return fileName; }

        // False after it was unplugged
        bool isConnected() const { return connected; }

        // Steam Input makes its own gamepad that the games use instead of the real one
        bool isFromSteam() const;

        // Whether a button was held at some point
        bool wasUsed() const { return used; }

    private:
        GamepadButtons readKeys();
        GamepadButtons readAxisButtons() const;
        bool           hasAxis(int axis) const;
        float          readAxis(int axis) const;

        int         fd;
        std::string fileName;
        input_id    id                   = {};
        uint8_t     axes[ABS_CNT / 8]    = {};  // One bit for each
        int         leftTrigger          = -1;
        int         rightTrigger         = -1;
        bool        connected            = true;
        bool        used                 = false;
    };
} // namespace vkBasalt
