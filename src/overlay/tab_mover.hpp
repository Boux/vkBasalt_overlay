#pragma once

#include "held_button.hpp"

struct ImGuiWindow;

namespace vkBasalt
{
    // Changes the place of the focused tab while R2 is held
    class TabMover
    {
    public:
        // Before ImGui::NewFrame. Returns what ImGui should get
        GamepadState update(const GamepadState& gamepad);

        // Shows how it works in the corner of the screen
        void renderHelp() const;

    private:
        void moveTab(ImGuiWindow* pTab, GamepadButtons pressed);
        void moveSideways(ImGuiWindow* pTab, int direction);
        void moveToStart(const ImGuiWindow* pTab);

        ImGuiWindow* pEnteredTab = nullptr; // Came from the left in the last frame
        HeldButton   r2{GamepadButton::R2, GamepadButton::DPAD | GamepadButton::L1 | GamepadButton::R1 | GamepadButton::A};
    };
} // namespace vkBasalt
