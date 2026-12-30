#include "imgui_overlay.hpp"
#include "effects/effect_registry.hpp"
#include "shader_packages/shader_downloader.hpp"

#include "imgui/imgui.h"

namespace vkBasalt
{
    void ImGuiOverlay::updateShaderDownloads()
    {
        if (!shaderDownloader.update())
            return;

        shaderPathsChanged   = true;
        shaderMgrInitialized = false; // The shader manager shows its own copy of the folders
        pEffectRegistry->retryFailedEffects();
        markDirty();
    }

    // On the same line as the name of the effect
    void ImGuiOverlay::renderMissingEffect(const std::string& effectName)
    {
        const std::string fileName = pEffectRegistry->getMissingFileName(effectName);
        const std::string error    = shaderDownloader.getError(fileName);

        ImGui::SameLine();
        if (shaderDownloader.isRequested(fileName))
        {
            ImGui::TextDisabled("Downloading...");
            return;
        }

        if (ImGui::SmallButton("Download"))
            shaderDownloader.request(fileName);
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Looks for %s in the shader packages of ReShade's installer.\nDownloads the whole package from GitHub, because shaders need its other files.", fileName.c_str());
        if (error.empty())
            return;

        ImGui::SameLine();
        ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "Failed");
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", error.c_str());
    }

} // namespace vkBasalt
