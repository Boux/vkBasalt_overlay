#include "gamepad_state.hpp"

#include "../logger.hpp"
#include "../util.hpp"

#include <algorithm>
#include <iterator>
#include <sstream>

namespace vkBasalt
{
    static constexpr const char* NO_BUTTONS = "None";

    // In the order of GamepadButton
    static constexpr const char* NAMES[] = {"A", "B", "X", "Y", "L1", "R1", "L2", "R2", "L3", "R3", "Select", "Start", "Up", "Down", "Left", "Right"};

    std::string getButtonNames(GamepadButtons buttons)
    {
        std::string names;
        for (size_t i = 0; i < std::size(NAMES); i++)
            if (buttons & 1 << i)
                names += (names.empty() ? "" : "+") + std::string(NAMES[i]);
        return names.empty() ? NO_BUTTONS : names;
    }

    GamepadButtons parseButtonNames(const std::string& names)
    {
        if (equalsIgnoreCase(names, NO_BUTTONS))
            return 0;

        GamepadButtons     buttons = 0;
        std::istringstream stream(names);
        for (std::string name; std::getline(stream, name, '+');)
        {
            const auto it = std::find_if(std::begin(NAMES), std::end(NAMES), [&](const char* known) { return equalsIgnoreCase(known, trim(name)); });
            if (it == std::end(NAMES))
            {
                Logger::err("unknown gamepad button " + name);
                return 0;
            }
            buttons |= 1 << (it - std::begin(NAMES));
        }
        return buttons;
    }
} // namespace vkBasalt
