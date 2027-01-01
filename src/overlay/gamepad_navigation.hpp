#pragma once

#include "../gamepad/gamepad_state.hpp"

#include <string>

namespace vkBasalt
{
    struct KeyboardState;

    // Controls the overlay with a gamepad. ImGui does most of it by itself
    class GamepadNavigation
    {
    public:
        // The buttons that opened the overlay mustn't press something in it
        void ignoreUntilReleased() { isIgnoring = true; }

        // Returns what the overlay should react to
        GamepadState filter(const GamepadState& gamepad);

        // Before ImGui::NewFrame
        void sendToImGui(const GamepadState& gamepad);

        // After ImGui::NewFrame
        void updateUsedDevice(const KeyboardState& keyboard);

        // B and Start, for the current window
        bool isBackPressed() const;
        bool isDonePressed() const;

    private:
        GamepadButtons replaceWithBigSteps(GamepadButtons buttons);

        bool           isIgnoring  = false;
        bool           isBusy      = false;  // B only leaves the slider or popup then
        bool           isTouched   = false;  // In this frame
        GamepadButtons lastButtons = 0;
        GamepadButtons stepButtons = 0;  // L1 and R1, from a press on a slider until they're released
    };

    // After ImGui::NewFrame. L1 and R1 change the tab
    void updateFocusedTab();

    // Before ImGui::End of a tab. From its last row, the D-pad goes to the first one, and the other way around
    void loopNavigation();

    // From 0 (in the middle) to 1
    float getStickStrength(float position);

    // Whether the gamepad was used last, and not the mouse or the keyboard
    bool isGamepadInUse();

    // Adds the button to the label while the gamepad is in use
    std::string addButtonHint(const char* label, const char* button);

    // B or Escape, for dialogs
    bool isCancelPressed();

    // Whether the gamepad could have changed something in this frame
    bool isGamepadPressed();

    // Whether the gamepad changes the slider that's being drawn
    bool isGamepadOnItem(unsigned int itemId);
} // namespace vkBasalt
