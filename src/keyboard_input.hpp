#pragma once

#include <cstdint>
#include <string>

namespace vkBasalt
{
    struct GameWindow;

    struct KeyboardState
    {
        std::string typedChars;     // Characters typed since last call
        std::string lastKeyName;    // X11 name of last key pressed (for keybind capture)
        bool backspace = false;
        bool del = false;
        bool enter = false;
        bool escape = false;
        bool left = false;
        bool right = false;
        bool home = false;
        bool end = false;
        bool copy = false;          // Ctrl+C
        bool paste = false;         // Ctrl+V
        bool undo = false;          // Ctrl+Z
        bool redo = false;          // Ctrl+Y or Ctrl+Shift+Z
        bool shift = false;         // Held, not only pressed since last call
        bool ctrl = false;          // Held too
    };

    // keySym and keyName are those of the key without modifiers. text is what the key types, control characters are ignored.
    void addKeyPress(KeyboardState& state, uint32_t keySym, const std::string& keyName, const std::string& text, bool isShiftHeld);

    uint32_t convertToKeySym(std::string key);

    // Once per frame, before isKeyPressed and getKeyboardState. On Wayland, WaylandConnection::update does this
    void updateKeys(const GameWindow& gameWindow);
    bool isKeyPressed(uint32_t ks, const GameWindow& gameWindow);

    // Key presses are only collected for getKeyboardState while enabled
    void setKeyboardEventsEnabled(bool enabled);
    KeyboardState getKeyboardState(const GameWindow& gameWindow);
} // namespace vkBasalt
