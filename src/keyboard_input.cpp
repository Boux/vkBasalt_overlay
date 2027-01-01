#include "keyboard_input.hpp"

#include "game_window.hpp"
#include "logger.hpp"
#include "wayland_connection.hpp"

#include <unordered_map>

#include <xkbcommon/xkbcommon-keysyms.h>

// TODO build without X11
#ifndef VKBASALT_X11
#define VKBASALT_X11 1
#endif

#if VKBASALT_X11
#include "keyboard_input_x11.hpp"
#endif

namespace vkBasalt
{
    static bool isModifierKey(uint32_t keySym)
    {
        switch (keySym)
        {
            case XKB_KEY_Shift_L:
            case XKB_KEY_Shift_R:
            case XKB_KEY_Control_L:
            case XKB_KEY_Control_R:
            case XKB_KEY_Alt_L:
            case XKB_KEY_Alt_R:
            case XKB_KEY_Super_L:
            case XKB_KEY_Super_R: return true;
            default: return false;
        }
    }

    static constexpr const char* CTRL_C = "\x03";
    static constexpr const char* CTRL_V = "\x16";
    static constexpr const char* CTRL_Y = "\x19";
    static constexpr const char* CTRL_Z = "\x1a";

    static bool isControlCharacter(char c)
    {
        return (c >= 0 && c < 0x20) || c == 0x7f;
    }

    void addKeyPress(KeyboardState& state, uint32_t keySym, const std::string& keyName, const std::string& text, bool isShiftHeld)
    {
        static const auto& editingKeys = *new std::unordered_map<uint32_t, bool KeyboardState::*>{ // Never destroyed, see basalt.cpp
            {XKB_KEY_BackSpace, &KeyboardState::backspace},
            {XKB_KEY_Delete, &KeyboardState::del},
            {XKB_KEY_Return, &KeyboardState::enter},
            {XKB_KEY_KP_Enter, &KeyboardState::enter},
            {XKB_KEY_Escape, &KeyboardState::escape},
            {XKB_KEY_Left, &KeyboardState::left},
            {XKB_KEY_Right, &KeyboardState::right},
            {XKB_KEY_Home, &KeyboardState::home},
            {XKB_KEY_End, &KeyboardState::end},
        };

        if (!isModifierKey(keySym) && !keyName.empty())
            state.lastKeyName = keyName;

        const auto editingKey = editingKeys.find(keySym);
        if (editingKey != editingKeys.end())
            state.*(editingKey->second) = true;
        else if (text == CTRL_C)
            state.copy = true;
        else if (text == CTRL_V)
            state.paste = true;
        else if (text == CTRL_Y || (text == CTRL_Z && isShiftHeld))
            state.redo = true;
        else if (text == CTRL_Z)
            state.undo = true;
        else if (!isControlCharacter(text[0]))
            state.typedChars += text;
    }

    uint32_t convertToKeySym(std::string key)
    {
#if VKBASALT_X11
        return convertToKeySymX11(key);
#endif
        return 0u;
    }

    void updateKeys(const GameWindow& gameWindow)
    {
#if VKBASALT_X11
        if (!usesWaylandInput(gameWindow))
            updateKeysX11();
#endif
    }

    bool isKeyPressed(uint32_t ks, const GameWindow& gameWindow)
    {
        if (usesWaylandInput(gameWindow))
            return gameWindow.wayland->isKeyPressed(ks);
#if VKBASALT_X11
        return isKeyPressedX11(ks);
#endif
        return false;
    }

    void setKeyboardEventsEnabled(bool enabled)
    {
#if VKBASALT_X11
        setKeyboardEventsEnabledX11(enabled);
#endif
    }

    KeyboardState getKeyboardState(const GameWindow& gameWindow)
    {
        if (usesWaylandInput(gameWindow))
            return gameWindow.wayland->getKeyboardState();
#if VKBASALT_X11
        return getKeyboardStateX11();
#endif
        return KeyboardState();
    }
} // namespace vkBasalt
