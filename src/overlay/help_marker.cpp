#include "help_marker.hpp"

#include "top_window.hpp"

#include "imgui/imgui.h"
#include "imgui/imgui_internal.h"

namespace vkBasalt
{
    bool renderHelpMarker()
    {
        constexpr ImVec4 TRANSPARENT = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);

        // A text can't be reached with the gamepad, so it's a button that looks like one
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0.0f, 0.0f));
        ImGui::PushStyleColor(ImGuiCol_Button, TRANSPARENT);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, TRANSPARENT);
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, TRANSPARENT);
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
        ImGui::SmallButton("(?)");
        ImGui::PopStyleColor(4);
        ImGui::PopStyleVar();
        return ImGui::IsItemHovered();
    }

    void renderInputHelp(const char* input, const char* text)
    {
        constexpr ImVec4 INPUT_COLOR = ImVec4(0.5f, 0.75f, 1.0f, 1.0f);

        ImGui::Bullet();
        ImGui::TextColored(INPUT_COLOR, "%s:", input);
        ImGui::SameLine();
        ImGui::TextUnformatted(text);
    }

    void beginCornerHelp()
    {
        constexpr float DISTANCE   = 20.0f;
        const ImVec2    screenSize = ImGui::GetIO().DisplaySize;
        beginTopWindow("Corner help", ImVec2(screenSize.x - DISTANCE, screenSize.y - DISTANCE), ImVec2(1.0f, 1.0f));
    }

    void endCornerHelp()
    {
        endTopWindow();
    }
} // namespace vkBasalt
