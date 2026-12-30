#include "imgui_overlay.hpp"
#include "config_serializer.hpp"
#include "reshade_preset.hpp"

#include <cstdlib>

#include "imgui/imgui.h"
#include "imgui/imfilebrowser.h"

namespace vkBasalt
{
    // Null until the first import, then it stays in the folder of the last preset
    static ImGui::FileBrowser* pPresetBrowser = nullptr;

    static void openPresetBrowser()
    {
        if (!pPresetBrowser)
        {
            const char* home = std::getenv("HOME");
            pPresetBrowser   = new ImGui::FileBrowser(ImGuiFileBrowserFlags_CloseOnEsc, home ? home : "/");
            pPresetBrowser->SetTitle("Select a ReShade preset");
            pPresetBrowser->SetTypeFilters({".ini", ".txt"});
        }
        pPresetBrowser->Open();
    }

    void ImGuiOverlay::loadConfig(const std::string& name)
    {
        // Signal to basalt.cpp to load this config
        pendingConfigPath = ConfigSerializer::getConfigsDir() + "/" + name + ".conf";
        saveConfigName[name.copy(saveConfigName, sizeof(saveConfigName) - 1)] = '\0';
        applyRequested = true;
        showMainView();
        importNotes.clear();
    }

    void ImGuiOverlay::importPreset(const std::string& path)
    {
        const ImportedPreset preset = importReshadePreset(path, *pEffectRegistry);
        importError = preset.error;
        if (!importError.empty())
            return;

        loadConfig(preset.configName);
        importNotes = preset.notes;
    }

    void ImGuiOverlay::renderConfigManagerView()
    {
        // Config management mode
        ImGui::Text("Manage Configs");
        ImGui::Separator();

        // Refresh config list and get current default
        configList = ConfigSerializer::listConfigs();
        std::string currentDefault = ConfigSerializer::getDefaultConfig();

        // Calculate button group width once
        float setDefaultWidth = ImGui::CalcTextSize("Set Default").x + ImGui::GetStyle().FramePadding.x * 2;
        float deleteWidth = ImGui::CalcTextSize("Delete").x + ImGui::GetStyle().FramePadding.x * 2;
        float buttonGroupWidth = setDefaultWidth + deleteWidth + ImGui::GetStyle().ItemSpacing.x;

        const float errorTextHeight = ImGui::CalcTextSize(importError.c_str(), nullptr, false, ImGui::GetContentRegionAvail().x).y;
        const float errorHeight     = importError.empty() ? 0.0f : errorTextHeight + ImGui::GetStyle().ItemSpacing.y;
        ImGui::BeginChild("ConfigList", ImVec2(0, -ImGui::GetFrameHeightWithSpacing() - errorHeight), false);
        float buttonGroupX = ImGui::GetContentRegionAvail().x - buttonGroupWidth;
        for (size_t i = 0; i < configList.size(); i++)
        {
            ImGui::PushID(static_cast<int>(i));
            const std::string& cfg = configList[i];

            // Selectable config name - click to load
            float nameWidth = buttonGroupX - ImGui::GetStyle().ItemSpacing.x;
            if (ImGui::Selectable(cfg.c_str(), false, 0, ImVec2(nameWidth, 0)))
            {
                loadConfig(cfg);
            }
            ImGui::SameLine(buttonGroupX);

            bool isDefault = (cfg == currentDefault);
            if (isDefault)
                ImGui::BeginDisabled();
            if (ImGui::SmallButton("Set Default"))
            {
                ConfigSerializer::setDefaultConfig(cfg);
            }
            if (isDefault)
                ImGui::EndDisabled();
            ImGui::SameLine();
            if (ImGui::SmallButton("Delete"))
            {
                ConfigSerializer::deleteConfig(cfg);
            }
            ImGui::PopID();
        }
        if (configList.empty())
        {
            ImGui::Text("No saved configs");
        }
        ImGui::EndChild();

        if (!importError.empty())
        {
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.4f, 0.4f, 1.0f));
            ImGui::TextWrapped("%s", importError.c_str());
            ImGui::PopStyleColor();
        }

        if (ImGui::Button("Back"))
            showMainView();

        ImGui::SameLine();
        if (ImGui::Button("Import ReShade preset..."))
        {
            importError.clear();
            ImGui::OpenPopup("ImportSource");
        }
        if (ImGui::BeginPopup("ImportSource"))
        {
            if (ImGui::MenuItem("From a file..."))
                openPresetBrowser();
            if (ImGui::MenuItem("From the clipboard", "Ctrl+V"))
                pasteRequested = true;
            ImGui::EndPopup();
        }

        if (!pPresetBrowser)
            return;

        pPresetBrowser->Display();
        if (!pPresetBrowser->HasSelected())
            return;

        importPreset(pPresetBrowser->GetSelected().string());
        pPresetBrowser->ClearSelected();
    }

} // namespace vkBasalt
