#include "imgui_overlay.hpp"
#include "config_serializer.hpp"
#include "logger.hpp"
#include "shader_folders.hpp"

#include <filesystem>
#include <algorithm>

#include "imgui/imgui.h"
#include "file_browser/file_browser.hpp"

namespace vkBasalt
{
    // Defined in view_shader_test.cpp
    void renderShaderTestResultsUI(
        const std::vector<std::tuple<std::string, std::string, bool, std::string>>& results);
}

namespace vkBasalt
{
    static constexpr const char* SHADER_FOLDER_KIND = "shaderFolder";  // For the file browser

    void ImGuiOverlay::renderShaderManagerView()
    {
        // Load config on first open
        if (!shaderMgrInitialized)
        {
            ShaderManagerConfig config = ConfigSerializer::loadShaderManagerConfig();
            shaderMgrParentDirs = config.parentDirectories;
            shaderMgrShaderPaths = config.discoveredShaderPaths;
            shaderMgrTexturePaths = config.discoveredTexturePaths;
            shaderMgrInitialized = true;
        }

        // Helper to save config (auto-save on any change)
        auto saveConfig = [&]() {
            ShaderManagerConfig config;
            config.parentDirectories = shaderMgrParentDirs;
            config.discoveredShaderPaths = shaderMgrShaderPaths;
            config.discoveredTexturePaths = shaderMgrTexturePaths;
            ConfigSerializer::saveShaderManagerConfig(config);
            shaderPathsChanged = true;
        };

        ImGui::BeginChild("ShaderMgrContent", ImVec2(0, 0), ImGuiChildFlags_NavFlattened);

        // Parent Directories section
        ImGui::Text("Parent Directories");
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Add directories containing ReShade shader packs.\nThey will be scanned for Shaders/ and Textures/ subdirectories.");

        if (ImGui::Button("Browse..."))
            getFileBrowser().open({.owner = SHADER_FOLDER_KIND, .kind = SHADER_FOLDER_KIND, .title = "Select Parent Directory", .fileTypes = {}, .folder = ""});

        // List parent directories with remove buttons
        ImGui::BeginChild("ParentDirList", ImVec2(0, 120), ImGuiChildFlags_Borders | ImGuiChildFlags_NavFlattened);
        int removeIdx = -1;
        for (size_t i = 0; i < shaderMgrParentDirs.size(); i++)
        {
            ImGui::PushID(static_cast<int>(i));
            if (ImGui::Button("X"))
                removeIdx = static_cast<int>(i);
            ImGui::SameLine();
            ImGui::TextUnformatted(shaderMgrParentDirs[i].c_str());
            ImGui::PopID();
        }
        if (shaderMgrParentDirs.empty())
            ImGui::TextDisabled("No directories added");
        ImGui::EndChild();

        if (removeIdx >= 0)
        {
            shaderMgrParentDirs.erase(shaderMgrParentDirs.begin() + removeIdx);
            saveConfig();
        }

        // Rescan button and stats
        ImGui::Spacing();
        if (ImGui::Button("Rescan All"))
        {
            ShaderManagerConfig found;
            for (const auto& parentDir : shaderMgrParentDirs)
            {
                if (std::filesystem::exists(parentDir) && std::filesystem::is_directory(parentDir))
                    addShaderFolders(parentDir, found);
            }
            shaderMgrShaderPaths  = found.discoveredShaderPaths;
            shaderMgrTexturePaths = found.discoveredTexturePaths;
            std::sort(shaderMgrShaderPaths.begin(), shaderMgrShaderPaths.end());
            std::sort(shaderMgrTexturePaths.begin(), shaderMgrTexturePaths.end());
            Logger::info("Shader Manager: Found " + std::to_string(shaderMgrShaderPaths.size()) +
                " shader paths, " + std::to_string(shaderMgrTexturePaths.size()) + " texture paths");
            saveConfig();
        }
        ImGui::SameLine();
        ImGui::TextDisabled("(%zu shader paths, %zu texture paths)",
            shaderMgrShaderPaths.size(), shaderMgrTexturePaths.size());

        // Shader test button and progress (implemented in view_shader_test.cpp)
        renderShaderTestSection();

        ImGui::Separator();

        // Discovered Shader Paths (collapsible)
        if (ImGui::TreeNode("Discovered Shader Paths"))
        {
            if (shaderMgrShaderPaths.empty())
                ImGui::TextDisabled("None - click Rescan All");
            else
            {
                int removeShaderIdx = -1;
                for (size_t i = 0; i < shaderMgrShaderPaths.size(); i++)
                {
                    ImGui::PushID(static_cast<int>(i));
                    if (ImGui::SmallButton("X"))
                        removeShaderIdx = static_cast<int>(i);
                    ImGui::SameLine();
                    ImGui::TextUnformatted(shaderMgrShaderPaths[i].c_str());
                    ImGui::PopID();
                }
                if (removeShaderIdx >= 0)
                {
                    shaderMgrShaderPaths.erase(shaderMgrShaderPaths.begin() + removeShaderIdx);
                    saveConfig();
                }
            }
            ImGui::TreePop();
        }

        // Discovered Texture Paths (collapsible)
        if (ImGui::TreeNode("Discovered Texture Paths"))
        {
            if (shaderMgrTexturePaths.empty())
                ImGui::TextDisabled("None - click Rescan All");
            else
            {
                int removeTextureIdx = -1;
                for (size_t i = 0; i < shaderMgrTexturePaths.size(); i++)
                {
                    ImGui::PushID(static_cast<int>(i) + 1000);  // Offset to avoid ID collision
                    if (ImGui::SmallButton("X"))
                        removeTextureIdx = static_cast<int>(i);
                    ImGui::SameLine();
                    ImGui::TextUnformatted(shaderMgrTexturePaths[i].c_str());
                    ImGui::PopID();
                }
                if (removeTextureIdx >= 0)
                {
                    shaderMgrTexturePaths.erase(shaderMgrTexturePaths.begin() + removeTextureIdx);
                    saveConfig();
                }
            }
            ImGui::TreePop();
        }

        // Test Results (collapsible, show after test completes)
        if (shaderTestComplete)
            renderShaderTestResultsUI(shaderTestResults);

        ImGui::EndChild();

        const std::optional<std::string> selectedPath = getFileBrowser().render(SHADER_FOLDER_KIND);
        if (!selectedPath || std::ranges::find(shaderMgrParentDirs, *selectedPath) != shaderMgrParentDirs.end())
            return;

        shaderMgrParentDirs.push_back(*selectedPath);
        saveConfig();
    }

} // namespace vkBasalt
