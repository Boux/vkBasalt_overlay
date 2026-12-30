#include "imgui_overlay.hpp"
#include "effects/effect_registry.hpp"

#include "imgui/imgui.h"

namespace vkBasalt
{
    namespace
    {
        void renderTimeCell(const std::optional<float>& milliseconds, const char* format)
        {
            ImGui::TableNextColumn();
            if (milliseconds)
                ImGui::Text(format, *milliseconds);
            else
                ImGui::TextDisabled("-");
        }

        const char* getStatus(const EffectRegistry& registry, const std::string& effectName)
        {
            if (registry.hasEffectFailed(effectName))
                return " (failed)";
            return registry.isEffectEnabled(effectName) ? "" : " (off)";
        }

        std::optional<float> getTotalGpuTime(const std::vector<EffectTime>& times)
        {
            std::optional<float> total;
            for (const EffectTime& time : times)
                if (time.gpuMilliseconds)
                    total = total.value_or(0.0f) + *time.gpuMilliseconds;
            return total;
        }
    } // anonymous namespace

    void ImGuiOverlay::renderEffectTimes()
    {
        ImGui::Text("Effects");
        ImGui::Separator();

        if (!state.effectsEnabled || state.effectTimes.empty())
        {
            ImGui::TextDisabled("No effects are running");
            return;
        }

        if (!ImGui::BeginTable("EffectTimes", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV))
            return;

        ImGui::TableSetupColumn("Effect", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("GPU per frame", ImGuiTableColumnFlags_WidthFixed);
        ImGui::TableSetupColumn("Loading", ImGuiTableColumnFlags_WidthFixed);
        ImGui::TableHeadersRow();

        for (const EffectTime& time : state.effectTimes)
        {
            ImGui::TableNextColumn();
            ImGui::Text("%s%s", time.effectName.c_str(), getStatus(*pEffectRegistry, time.effectName));
            renderTimeCell(time.gpuMilliseconds, "%.2f ms");
            renderTimeCell(time.loadMilliseconds, "%.0f ms");
        }

        ImGui::TableNextColumn();
        ImGui::Text("Total");
        renderTimeCell(getTotalGpuTime(state.effectTimes), "%.2f ms");
        ImGui::EndTable();

        if (pEffectRegistry->isHudMasked())
            ImGui::TextDisabled("Without the work for keeping effects off the HUD");
    }
} // namespace vkBasalt
