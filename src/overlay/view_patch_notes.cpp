#include "imgui_overlay.hpp"
#include "build_number.hpp"
#include "patch_notes.hpp"
#include "settings_manager.hpp"

#include <algorithm>

#include "imgui/imgui.h"
#include "imgui/imgui_internal.h"

namespace vkBasalt
{
    namespace
    {
        constexpr const char* PATCH_NOTES_POPUP = "Patch notes";
        constexpr ImVec2      MAX_LIST_SIZE     = ImVec2(520.0f, 360.0f);

        ImVec2 getListSize()
        {
            const ImVec2 screenSize = ImGui::GetMainViewport()->WorkSize;
            return ImVec2(std::min(MAX_LIST_SIZE.x, screenSize.x * 0.8f), std::min(MAX_LIST_SIZE.y, screenSize.y * 0.6f));
        }

        void renderChanges(const PatchNotes& notes, bool isOpen)
        {
            if (!ImGui::CollapsingHeader(notes.version, isOpen ? ImGuiTreeNodeFlags_DefaultOpen : ImGuiTreeNodeFlags_None))
                return;

            for (const char* change : notes.changes)
            {
                ImGui::Bullet();
                ImGui::TextWrapped("%s", change);
            }
            ImGui::Spacing();
        }

        bool isClickedOutside()
        {
            constexpr ImGuiHoveredFlags FLAGS = ImGuiHoveredFlags_RootAndChildWindows | ImGuiHoveredFlags_AllowWhenBlockedByActiveItem;
            return ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !ImGui::IsWindowHovered(FLAGS);
        }
    } // anonymous namespace

    void ImGuiOverlay::renderPatchNotesPopup()
    {
        const bool isNew = hasNewPatchNotes(settingsManager.getSeenPatchNotes());
        if (patchNotesRequested || (isNew && !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup)))
            ImGui::OpenPopup(PATCH_NOTES_POPUP);
        patchNotesRequested = false;

        ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
        if (!ImGui::BeginPopupModal(PATCH_NOTES_POPUP, nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings))
            return;

        // When the overlay opens for the first time, ImGui puts the docked windows on top of everything
        ImGui::BringWindowToDisplayFront(ImGui::GetCurrentWindow());

        const PatchNotes& newest = getPatchNotes().front();
        ImGui::Text("vkBasalt overlay %s", newest.version);
        ImGui::SameLine();
        ImGui::TextDisabled("(%s)", BUILD_NUMBER);

        ImGui::BeginChild("PatchNotes", getListSize(), ImGuiChildFlags_Borders);
        for (const PatchNotes& notes : getPatchNotes())
            renderChanges(notes, &notes == &newest);
        ImGui::EndChild();

        if (ImGui::Button("Close", ImVec2(80, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape) || isClickedOutside())
        {
            ImGui::CloseCurrentPopup();
            if (isNew)
            {
                settingsManager.setSeenPatchNotes(newest.version);
                saveSettings();
            }
        }
        ImGui::EndPopup();
    }
} // namespace vkBasalt
