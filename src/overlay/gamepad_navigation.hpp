#pragma once

#include "../gamepad/gamepad_state.hpp"

#include <string>

namespace vkBasalt
{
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

        // B and Start, for the current window
        bool isBackPressed() const;
        bool isDonePressed() const;

    private:
        bool isIgnoring = false;
        bool isBusy     = false;  // B only leaves the slider or popup then
    };

    // After ImGui::NewFrame. L1 and R1 change the tab
    void updateFocusedTab();

    // B or Escape, for dialogs
    bool isCancelPressed();

    // Adds the button to the label while the user has a gamepad in their hands
    std::string addButtonHint(const char* label, const char* button);

    // Whether the gamepad could have changed something in this frame
    bool isGamepadPressed();

    // Whether the gamepad changes the slider that's being drawn
    bool isGamepadOnItem(unsigned int itemId);
} // namespace vkBasalt
