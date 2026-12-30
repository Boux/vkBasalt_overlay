#pragma once

#include <cstdint>
#include <string>
#include "keyboard_input.hpp"

namespace vkBasalt
{
    uint32_t convertToKeySymX11(std::string key);
    void     updateKeysX11();
    bool     isKeyPressedX11(uint32_t ks);
    void setKeyboardEventsEnabledX11(bool enabled);
    KeyboardState getKeyboardStateX11();

    // For the focus check - returns the keyboard display connection, nullptr without X11
    void* getKeyboardDisplay();
} // namespace vkBasalt
