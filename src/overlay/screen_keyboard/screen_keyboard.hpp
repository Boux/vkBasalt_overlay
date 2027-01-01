#pragma once

#include "../../gamepad/gamepad_state.hpp"
#include "key_grid.hpp"

namespace vkBasalt
{
    struct KeyboardState;

    // Types into text fields with the gamepad
    class ScreenKeyboard
    {
    public:
        // Before ImGui::NewFrame. Adds what was typed to the keys of the real keyboard, and returns what the rest of the overlay should get
        GamepadState update(const GamepadState& gamepad, KeyboardState& keyboard);

        // After everything else in the overlay, so that it's on top
        void render();

        bool isOpen() const { return isVisible; }

    private:
        GamepadButtons getPressedButtons(GamepadButtons buttons);
        void           type(GamepadButtons held, GamepadButtons pressed, KeyboardState& keyboard);
        void           renderKeys() const;

        KeyGrid        grid;
        unsigned int   usedField      = 0;  // ImGui's ID of it
        bool           isVisible      = false;
        float          heldTime       = 0.0f;
        GamepadButtons lastButtons    = 0;
        GamepadButtons ignoredButtons = 0;
    };

    // Before a text field. ImGui only starts typing with Y, and A does nothing
    void allowTypingWithA(const char* label);
} // namespace vkBasalt
