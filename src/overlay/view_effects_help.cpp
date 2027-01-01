#include "imgui_overlay.hpp"
#include "help_marker.hpp"
#include "settings_manager.hpp"

#include <span>

#include "imgui/imgui.h"

namespace vkBasalt
{
    namespace
    {
        constexpr ImVec4 INPUT_COLOR = ImVec4(0.5f, 0.75f, 1.0f, 1.0f);

        struct HelpLine
        {
            const char* input; // A line without one belongs to the line above it
            const char* text;
        };

        constexpr HelpLine MOUSE_EFFECTS[] = {
            {"Click", "open or close an effect"},
            {"Right-click", "menu of an effect"},
            {"Drag", "change the order"},
            {"Ctrl+click, Shift+click", "select several effects"},
            {nullptr, "The menu and dragging then change all of them"},
            {nullptr, "Ctrl+C copies them, Del removes them"},
            {"Ctrl+V", "paste effects, also into another config"},
            {"Ctrl+Z, Ctrl+Y", "undo, redo"},
        };

        constexpr HelpLine MOUSE_SLIDERS[] = {
            {"Right-click", "type a number"},
            {"Shift+drag", "small changes"},
            {"Double-click", "back to the default"},
        };

        constexpr HelpLine GAMEPAD_EFFECTS[] = {
            {"A", "open or close an effect"},
            {"Y or Select", "menu of an effect, with copy and paste"},
            {"X", "select several effects"},
            {nullptr, "The menu then changes all of them"},
        };

        constexpr HelpLine GAMEPAD_SLIDERS[] = {
            {"A", "start or stop changing it"},
            {nullptr, "D-pad: small steps"},
            {nullptr, "L1, R1: big steps"},
        };

        constexpr HelpLine GAMEPAD_OVERLAY[] = {
            {"L1, R1", "change the tab"},
            {"Left stick", "scroll"},
            {"B", "go back"},
        };

        void renderLine(const HelpLine& line)
        {
            if (!line.input)
            {
                ImGui::Indent();
                ImGui::BulletText("%s", line.text);
                ImGui::Unindent();
                return;
            }

            ImGui::Bullet();
            ImGui::TextColored(INPUT_COLOR, "%s:", line.input);
            ImGui::SameLine();
            ImGui::TextUnformatted(line.text);
        }

        void renderSection(const char* title, std::span<const HelpLine> lines)
        {
            ImGui::SeparatorText(title);
            for (const auto& line : lines)
                renderLine(line);
        }

        void renderGamepadHelp(const std::string& overlayButtons)
        {
            renderSection("Effects", GAMEPAD_EFFECTS);
            renderSection("Sliders", GAMEPAD_SLIDERS);
            renderSection("Overlay", GAMEPAD_OVERLAY);
            if (parseButtonNames(overlayButtons) != 0)
                renderLine({overlayButtons.c_str(), "close the overlay"});
        }

        void renderMouseHelp()
        {
            renderSection("Effects", MOUSE_EFFECTS);
            renderSection("Sliders", MOUSE_SLIDERS);
        }
    } // anonymous namespace

    void ImGuiOverlay::renderEffectsHelp()
    {
        if (!renderHelpMarker() || !ImGui::BeginTooltip())
            return;

        if (gamepadNavigation.isInUse())
            renderGamepadHelp(settingsManager.getOverlayGamepadButtons());
        else
            renderMouseHelp();
        ImGui::EndTooltip();
    }
} // namespace vkBasalt
