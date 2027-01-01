#include "imgui_overlay.hpp"
#include "config.hpp"
#include "config_serializer.hpp"
#include "reshade_preset.hpp"
#include "running_game.hpp"

#include <algorithm>
#include <utility>

#include "imgui/imgui.h"
#include "configs/config_row.hpp"
#include "file_browser/file_browser.hpp"

namespace vkBasalt
{
    namespace
    {
        constexpr const char* CONFIGS_POPUP = "Configs";
        constexpr const char* IMPORT_POPUP  = "ImportSource";
        constexpr const char* PRESET_KIND   = "preset"; // For the file browser
        constexpr ImVec2      DIALOG_SIZE   = ImVec2(460, 420);
        constexpr ImVec2      MIN_SIZE      = ImVec2(360, 220);
        constexpr ImVec4      ERROR_COLOR   = ImVec4(1.0f, 0.4f, 0.4f, 1.0f);

        bool beginDialog()
        {
            const ImGuiViewport* pViewport = ImGui::GetMainViewport();
            const ImVec2         maxSize   = pViewport->WorkSize;
            ImGui::SetNextWindowPos(pViewport->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
            ImGui::SetNextWindowSize(DIALOG_SIZE, ImGuiCond_FirstUseEver);
            ImGui::SetNextWindowSizeConstraints(ImVec2(std::min(MIN_SIZE.x, maxSize.x), std::min(MIN_SIZE.y, maxSize.y)), maxSize);
            return ImGui::BeginPopupModal(CONFIGS_POPUP, nullptr, ImGuiWindowFlags_NoCollapse);
        }

        void renderDefault(const char* label, const std::string& gameId, const std::vector<std::string>& names)
        {
            const std::string defaultName = ConfigSerializer::getDefaultConfig(gameId);
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(label);
            ImGui::SameLine();
            if (defaultName.empty())
                return ImGui::TextDisabled("none");

            ImGui::TextUnformatted(defaultName.c_str());
            if (std::ranges::count(names, defaultName) == 0)
            {
                ImGui::SameLine();
                ImGui::TextColored(ERROR_COLOR, "(not found)");
            }
            ImGui::SameLine();
            ImGui::PushID(label);
            if (ImGui::Button("Clear"))
                ConfigSerializer::setDefaultConfig("", gameId);
            ImGui::PopID();
        }

        void renderError(const std::string& error)
        {
            ImGui::PushStyleColor(ImGuiCol_Text, ERROR_COLOR);
            ImGui::TextWrapped("%s", error.c_str());
            ImGui::PopStyleColor();
        }

        float getErrorHeight(const std::string& error)
        {
            if (error.empty())
                return 0.0f;
            return ImGui::CalcTextSize(error.c_str(), nullptr, false, ImGui::GetContentRegionAvail().x).y + ImGui::GetStyle().ItemSpacing.y;
        }

        // The config below it in the list, or the one above the last one
        std::string findNeighbor(const std::vector<std::string>& names, const std::string& name)
        {
            const auto row = std::ranges::find(names, name);
            if (row == names.end() || names.size() < 2)
                return "";
            return std::next(row) == names.end() ? *std::prev(row) : *std::next(row);
        }
    } // anonymous namespace

    void ImGuiOverlay::loadConfig(const std::string& name)
    {
        switchToConfig(std::make_shared<Config>(ConfigSerializer::getConfigPath(name)), name);
    }

    void ImGuiOverlay::switchToConfig(std::shared_ptr<Config> config, const std::string& name)
    {
        // Signal to basalt.cpp to load this config
        pendingConfig = std::move(config);
        saveConfigName[name.copy(saveConfigName, sizeof(saveConfigName) - 1)] = '\0';
        applyRequested = true;
        checkEffectHistory();
        showMainView();
        importNotes.clear();
    }

    void ImGuiOverlay::renameConfig(const std::string& name, const std::string& newName)
    {
        if (!ConfigSerializer::renameConfig(name, newName))
        {
            configError = "Couldn't rename " + name + ".";
            return;
        }

        const RenamedConfig renamed = {name, newName, ConfigSerializer::getConfigPath(name), ConfigSerializer::getConfigPath(newName)};
        state.config->followRename(renamed.oldPath, renamed.newPath);
        effectHistory.followRename(renamed);
        configToFocus = newName;
        if (saveConfigName == name)
            saveConfigName[newName.copy(saveConfigName, sizeof(saveConfigName) - 1)] = '\0';
    }

    void ImGuiOverlay::deleteConfig(const std::string& name)
    {
        const std::string neighbor = findNeighbor(ConfigSerializer::listConfigs(), name);
        if (ConfigSerializer::deleteConfig(name))
            configToFocus = neighbor;
        else
            configError = "Couldn't delete " + name + ".";
    }

    void ImGuiOverlay::importPreset(const std::string& path)
    {
        const ImportedPreset preset = importReshadePreset(path, *pEffectRegistry);
        configError = preset.error;
        if (!configError.empty())
            return;

        loadConfig(preset.configName);
        importNotes = preset.notes;
    }

    void ImGuiOverlay::handleConfigRequest(const std::string& name, const ConfigRequest& request)
    {
        if (request.action == ConfigAction::NONE)
            return;

        configError.clear();
        switch (request.action)
        {
            case ConfigAction::LOAD: return loadConfig(name);
            case ConfigAction::RENAME: return renameConfig(name, request.newName);
            case ConfigAction::REMOVE: return deleteConfig(name);
            case ConfigAction::SET_GAME_DEFAULT: ConfigSerializer::setDefaultConfig(name, getRunningGame().id); return;
            case ConfigAction::CLEAR_GAME_DEFAULT: ConfigSerializer::setDefaultConfig("", getRunningGame().id); return;
            case ConfigAction::SET_DEFAULT: ConfigSerializer::setDefaultConfig(name); return;
            case ConfigAction::CLEAR_DEFAULT: ConfigSerializer::setDefaultConfig(""); return;
            case ConfigAction::NONE: return;
        }
    }

    void ImGuiOverlay::openConfigsDialog()
    {
        configError.clear();
        inConfigsDialog = true;
        ImGui::OpenPopup(CONFIGS_POPUP);
    }

    void ImGuiOverlay::renderConfigsDialog()
    {
        if (!beginDialog())
        {
            inConfigsDialog = false;
            return;
        }

        const std::vector<std::string> names = ConfigSerializer::listConfigs();
        ImGui::TextDisabled("Game: %s", getRunningGame().name.c_str());
        renderDefault("Default for this game:", getRunningGame().id, names);
        renderDefault("Default for all games:", "", names);
        ImGui::Separator();
        renderConfigList(names);
        if (!configError.empty())
            renderError(configError);
        renderImportButton();
        ImGui::SameLine();
        const bool isClosed = ImGui::Button(addButtonHint("Close", "B").c_str()) || (isCancelPressed() && gamepadNavigation.isOnTop());
        loopNavigation();

        // Loading a config also ends the dialog
        if (isClosed || !inConfigsDialog)
            ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }

    void ImGuiOverlay::renderConfigList(const std::vector<std::string>& names)
    {
        const std::string gameDefault = ConfigSerializer::getDefaultConfig(getRunningGame().id);
        const std::string defaultName = ConfigSerializer::getDefaultConfig();
        const float buttonHeight = ImGui::GetFrameHeightWithSpacing();
        ImGui::BeginChild("ConfigList", ImVec2(0, -buttonHeight - getErrorHeight(configError)), ImGuiChildFlags_NavFlattened);
        const std::string focused = std::exchange(configToFocus, "");
        for (const std::string& name : names)
        {
            const ConfigRow row = {.name = name, .isGameDefault = name == gameDefault, .isDefault = name == defaultName, .takesFocus = name == focused};
            handleConfigRequest(name, renderConfigRow(row, names));
        }
        if (names.empty())
            ImGui::TextDisabled("No saved configs");
        ImGui::EndChild();
    }

    void ImGuiOverlay::renderImportButton()
    {
        if (ImGui::Button("Import ReShade preset..."))
        {
            configError.clear();
            ImGui::OpenPopup(IMPORT_POPUP);
        }
        if (ImGui::BeginPopup(IMPORT_POPUP))
        {
            if (ImGui::MenuItem("From a file..."))
                getFileBrowser().open({.owner = PRESET_KIND, .kind = PRESET_KIND, .title = "Select a ReShade preset", .fileTypes = {".ini", ".txt"}, .folder = ""});
            if (ImGui::MenuItem("From the clipboard", "Ctrl+V"))
                pasteRequested = true;
            ImGui::EndPopup();
        }

        if (const std::optional<std::string> path = getFileBrowser().render(PRESET_KIND))
            importPreset(*path);
    }
} // namespace vkBasalt
