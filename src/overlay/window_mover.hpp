#pragma once

#include "held_button.hpp"

#include "imgui/imgui.h"

namespace vkBasalt
{
    // Moves and resizes the focused window while L2 is held. Pinned tabs can only be resized
    class WindowMover
    {
    public:
        // Before ImGui::NewFrame. Returns what ImGui should get
        GamepadState update(const GamepadState& gamepad);

        // Shows how it works in the corner of the screen
        void renderHelp() const;

    private:
        void changeWindow(const GamepadState& gamepad);

        HeldButton l2{GamepadButton::L2, GamepadButton::DPAD};
        ImVec2     unmovedPart; // Less than a pixel, kept for the next frames
        ImVec2     unresizedPart;
    };
} // namespace vkBasalt
