#include "help_marker.hpp"

#include "imgui/imgui.h"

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
} // namespace vkBasalt
