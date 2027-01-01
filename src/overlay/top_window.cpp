#include "top_window.hpp"

#include "imgui/imgui.h"
#include "imgui/imgui_internal.h"

namespace vkBasalt
{
    void beginTopWindow(const char* name, const ImVec2& position, const ImVec2& pivot)
    {
        constexpr ImGuiWindowFlags FLAGS = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoDocking
                                         | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_AlwaysAutoResize;

        ImGui::SetNextWindowPos(position, ImGuiCond_Always, pivot);
        ImGui::Begin(name, nullptr, FLAGS);
        ImGui::BringWindowToDisplayFront(ImGui::GetCurrentWindow());
    }

    void endTopWindow()
    {
        ImGui::End();
    }
} // namespace vkBasalt
