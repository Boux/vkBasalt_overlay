#pragma once

#include "../gamepad/gamepad_state.hpp"

#include "imgui/imgui.h"

namespace vkBasalt
{
    // Moves and resizes the focused window while L2 is held
    class WindowMover
    {
    public:
        // Before ImGui::NewFrame. Returns what ImGui should get
        GamepadState update(const GamepadState& gamepad);

        // Shows how it works in the corner of the screen
        void renderHelp() const;

    private:
        void changeWindow(const GamepadState& gamepad);

        bool           isActive       = false;
        bool           isStickIgnored = false;
        GamepadButtons ignoredButtons = 0;
        ImVec2         unmovedPart; // Less than a pixel, kept for the next frames
        ImVec2         unresizedPart;
    };
} // namespace vkBasalt
