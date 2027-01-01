#include "imgui_overlay.hpp"
#include "settings_manager.hpp"

#include <algorithm>
#include <bit>

#include "imgui/imgui.h"

namespace vkBasalt
{
    namespace
    {
        constexpr int MIN_BUTTONS = 2; // Games and the overlay itself need the single ones
    }

    void ImGuiOverlay::setGamepadShortcut(GamepadButtons buttons)
    {
        settingsManager.setOverlayGamepadButtons(getButtonNames(buttons));
        listeningForGamepad = false;
        gamepadNavigation.ignoreUntilReleased();
        saveSettings();
    }

    // The shortcut is what was held when the first button is released
    void ImGuiOverlay::recordGamepadShortcut()
    {
        const bool isReleased = recordedButtons & ~gamepad.buttons;
        if (isReleased && std::popcount(recordedButtons) >= MIN_BUTTONS)
            return setGamepadShortcut(recordedButtons);
        recordedButtons = gamepad.buttons;
    }

    void ImGuiOverlay::renderGamepadShortcut()
    {
        ImGui::Text("Overlay (Gamepad):");
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Buttons that show/hide this overlay when they're held together");
        ImGui::SameLine(150);

        const std::string& names = settingsManager.getOverlayGamepadButtons();
        const std::string  label = (listeningForGamepad ? "Hold buttons..." : names) + "###gamepadShortcut";
        const float        width = std::max(100.0f, ImGui::CalcTextSize(label.c_str(), nullptr, true).x + 2.0f * ImGui::GetStyle().FramePadding.x);
        if (listeningForGamepad)
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.8f, 0.4f, 0.1f, 1.0f));
        const bool isClicked = ImGui::Button(label.c_str(), ImVec2(width, 0));
        if (listeningForGamepad)
            ImGui::PopStyleColor();
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Click, hold at least two buttons of the gamepad together, then release them");

        if (listeningForGamepad)
            recordGamepadShortcut();
        if (isClicked)
        {
            listeningForGamepad = !listeningForGamepad;
            recordedButtons     = 0;
            gamepadNavigation.ignoreUntilReleased();
        }

        ImGui::SameLine();
        ImGui::BeginDisabled(parseButtonNames(names) == 0);
        if (ImGui::Button("Off"))
            setGamepadShortcut(0);
        ImGui::EndDisabled();

        if (gamepad.isConnected)
            ImGui::TextDisabled("D-pad: move   A: select   B: back\nL1/R1: change the tab\nX: select several effects   Y: menu of an effect\nHold L2: move or resize the window\nHold R2: move or pin the tab");
    }
} // namespace vkBasalt
