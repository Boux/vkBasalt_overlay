#include "config_row.hpp"

#include "../gamepad_navigation.hpp"
#include "../screen_keyboard/screen_keyboard.hpp"

#include <algorithm>
#include <cmath>

#include "imgui/imgui.h"
#include "imgui/imgui_internal.h"

namespace vkBasalt
{
    namespace
    {
        constexpr const char*      MENU         = "Config menu";
        constexpr const char*      RENAME_POPUP = "Rename config";
        constexpr const char*      DELETE_POPUP = "Delete config";
        constexpr ImVec2           BUTTON_SIZE  = ImVec2(100, 0);
        constexpr ImVec4           ERROR_COLOR  = ImVec4(1.0f, 0.4f, 0.4f, 1.0f);
        constexpr ImGuiWindowFlags POPUP_FLAGS  = ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings;

        char typedName[256] = ""; // Only one config can be renamed at a time

        // For the row that starts at the cursor, with the button at its end
        bool isRowHovered()
        {
            const ImVec2 position = ImGui::GetCursorScreenPos();
            const float  top      = position.y - std::floor(ImGui::GetStyle().ItemSpacing.y * 0.5f);
            const ImVec2 rowEnd(position.x + ImGui::GetContentRegionAvail().x, top + ImGui::GetTextLineHeightWithSpacing());
            return ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) && ImGui::IsMouseHoveringRect(ImVec2(position.x, top), rowEnd);
        }

        bool hasOpenPopup()
        {
            return ImGui::IsPopupOpen(MENU) || ImGui::IsPopupOpen(RENAME_POPUP) || ImGui::IsPopupOpen(DELETE_POPUP);
        }

        std::string findNameError(const std::string& name, const std::string& newName, const std::vector<std::string>& allNames)
        {
            if (newName.find('/') != std::string::npos)
                return "A name can't have a \"/\" in it.";
            if (newName != name && std::ranges::count(allNames, newName) > 0)
                return "There's already a config with this name.";
            return "";
        }

        void openRenamePopup(const std::string& name)
        {
            typedName[name.copy(typedName, sizeof(typedName) - 1)] = '\0';
            ImGui::OpenPopup(RENAME_POPUP);
        }

        const char* describeDefault(const ConfigRow& row)
        {
            if (row.isGameDefault && row.isDefault)
                return "this game, all games";
            if (row.isGameDefault)
                return "this game";
            return row.isDefault ? "all games" : "";
        }

        ConfigAction renderMenu(const ConfigRow& row)
        {
            if (!ImGui::BeginPopup(MENU))
                return ConfigAction::NONE;

            ConfigAction action = ConfigAction::NONE;
            ImGui::TextDisabled("%s", row.name.c_str());
            ImGui::Separator();
            if (ImGui::MenuItem("Rename..."))
                action = ConfigAction::RENAME;
            if (ImGui::MenuItem(row.isGameDefault ? "Clear default for this game" : "Set as default for this game"))
                action = row.isGameDefault ? ConfigAction::CLEAR_GAME_DEFAULT : ConfigAction::SET_GAME_DEFAULT;
            if (ImGui::MenuItem(row.isDefault ? "Clear default for all games" : "Set as default for all games"))
                action = row.isDefault ? ConfigAction::CLEAR_DEFAULT : ConfigAction::SET_DEFAULT;
            ImGui::Separator();
            if (ImGui::MenuItem("Delete..."))
                action = ConfigAction::REMOVE;
            ImGui::EndPopup();
            return action;
        }

        bool beginQuestion(const char* popup)
        {
            ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
            return ImGui::BeginPopupModal(popup, nullptr, POPUP_FLAGS);
        }

        // Returns the new name once
        std::string renderRenamePopup(const std::string& name, const std::vector<std::string>& allNames)
        {
            if (!beginQuestion(RENAME_POPUP))
                return "";

            ImGui::Text("New name for \"%s\":", name.c_str());
            if (ImGui::IsWindowAppearing())
                ImGui::SetKeyboardFocusHere();
            allowTypingWithA("##name");
            ImGui::SetNextItemWidth(std::max(ImGui::GetContentRegionAvail().x, 300.0f));
            bool isEntered = ImGui::InputText("##name", typedName, sizeof(typedName), ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
            if (isGamepadInUse())
                isEntered = false; // The on-screen keyboard also sends Enter when it's closed

            const std::string error     = findNameError(name, typedName, allNames);
            const bool        canRename = error.empty() && typedName[0] != '\0';
            if (isEntered && !canRename)
                ImGui::SetKeyboardFocusHere(-1);
            ImGui::TextColored(ERROR_COLOR, "%s", error.c_str());

            ImGui::BeginDisabled(!canRename);
            const bool isClicked = ImGui::Button(addButtonHint("Rename", "Start").c_str(), BUTTON_SIZE);
            ImGui::EndDisabled();
            ImGui::SameLine();
            const bool isRefused = ImGui::Button(addButtonHint("Cancel", "B").c_str(), BUTTON_SIZE) || isCancelPressed();

            const bool isAccepted = canRename && (isClicked || isEntered || ImGui::IsKeyPressed(ImGuiKey_GamepadStart, false));
            if (isAccepted || isRefused)
                ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
            return isAccepted ? typedName : "";
        }

        // Returns true once if it should be deleted
        bool renderDeletePopup(const std::string& name)
        {
            if (!beginQuestion(DELETE_POPUP))
                return false;

            ImGui::Text("Delete \"%s\"? This can't be undone.", name.c_str());
            ImGui::Spacing();
            const bool isAccepted = ImGui::Button("Delete", BUTTON_SIZE);
            ImGui::SameLine();
            const bool isRefused = ImGui::Button(addButtonHint("Cancel", "B").c_str(), BUTTON_SIZE) || isCancelPressed();
            if (isAccepted || isRefused)
                ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
            return isAccepted;
        }

        // Returns whether the name was clicked
        bool renderName(const ConfigRow& row, bool isFirst)
        {
            const ImGuiStyle& style       = ImGui::GetStyle();
            const float       rowWidth    = ImGui::GetContentRegionAvail().x;
            const float       menuWidth   = ImGui::CalcTextSize("...").x + style.FramePadding.x * 2;
            const float       menuX       = ImGui::GetCursorPosX() + rowWidth - menuWidth;
            const char*       defaultText = describeDefault(row);
            const bool        hasDefault  = row.isGameDefault || row.isDefault;
            const float       defaultX    = menuX - ImGui::CalcTextSize(defaultText).x - style.ItemSpacing.x;
            const float       nameWidth   = (hasDefault ? defaultX : menuX) - ImGui::GetCursorPosX() - style.ItemSpacing.x;
            const int         highlighted = isRowHovered() || hasOpenPopup() ? int(ImGuiSelectableFlags_Highlight) : 0;

            const bool isClicked = ImGui::Selectable(row.name.c_str(), false, highlighted, ImVec2(nameWidth, 0));
            if (isFirst)
                ImGui::SetItemDefaultFocus();
            if (row.takesFocus)
                ImGui::FocusItem();
            if (row.takesFocus && isGamepadInUse())
                ImGui::SetNavCursorVisible(true);
            if (ImGui::IsItemFocused() && isMenuPressed())
                ImGui::OpenPopup(MENU);
            ImGui::OpenPopupOnItemClick(MENU, ImGuiPopupFlags_MouseButtonRight);

            if (hasDefault)
            {
                ImGui::SameLine(defaultX);
                ImGui::TextDisabled("%s", defaultText);
            }
            ImGui::SameLine(menuX);
            if (ImGui::SmallButton("..."))
                ImGui::OpenPopup(MENU);
            return isClicked;
        }
    } // anonymous namespace

    ConfigRequest renderConfigRow(const ConfigRow& row, const std::vector<std::string>& allNames)
    {
        const std::string& name = row.name;
        ImGui::PushID(name.c_str());
        const bool         isClicked = renderName(row, name == allNames.front());
        const ConfigAction action    = renderMenu(row);
        if (action == ConfigAction::RENAME)
            openRenamePopup(name);
        if (action == ConfigAction::REMOVE)
            ImGui::OpenPopup(DELETE_POPUP);
        const std::string newName   = renderRenamePopup(name, allNames);
        const bool        isDeleted = renderDeletePopup(name);
        ImGui::PopID();

        if (isClicked)
            return {ConfigAction::LOAD};
        if (!newName.empty() && newName != name)
            return {ConfigAction::RENAME, newName};
        if (isDeleted)
            return {ConfigAction::REMOVE};
        const bool isQuestion = action == ConfigAction::RENAME || action == ConfigAction::REMOVE;
        return {isQuestion ? ConfigAction::NONE : action};
    }
} // namespace vkBasalt
