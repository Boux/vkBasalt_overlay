#include "../field_editor.hpp"
#include "../../../imgui/imgui.h"

namespace vkBasalt
{
    class TechniquesFieldEditor : public FieldEditor
    {
    public:
        bool render(EffectParam& param) override
        {
            auto& p = static_cast<TechniquesParam&>(param);

            ImGui::TextUnformatted(p.label.c_str());
            ImGui::SameLine();
            ImGui::TextDisabled("(?)");
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("This shader file has several effects. You can turn on more than one.");

            bool changed = false;
            ImGui::Indent();
            for (size_t i = 0; i < p.techniques.size(); i++)
            {
                ImGui::PushID(static_cast<int>(i));
                changed |= renderTechnique(p, p.techniques[i]);
                ImGui::PopID();
            }
            if (!p.drawsToScreen())
                renderWarning("Nothing changes, because no technique that draws to the screen is on.");
            ImGui::Unindent();
            return changed;
        }

        void resetToDefault(EffectParam& param) override
        {
            param.resetToDefault();
        }

    private:
        static void renderWarning(const char* text)
        {
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.8f, 0.3f, 1.0f));
            ImGui::TextWrapped("%s", text);
            ImGui::PopStyleColor();
        }

        static bool renderTechnique(TechniquesParam& p, const Technique& technique)
        {
            bool       isRunning = p.isRunning(technique.name);
            const bool changed   = ImGui::Checkbox(technique.label.c_str(), &isRunning);
            if (changed)
                p.setRunning(technique.name, isRunning);

            const char* help = technique.drawsToScreen ? "" : "Doesn't draw to the screen. The other ones can need it.";
            const char* gap  = technique.tooltip.empty() || technique.drawsToScreen ? "" : "\n";
            if (ImGui::IsItemHovered() && (!technique.tooltip.empty() || !technique.drawsToScreen))
                ImGui::SetTooltip("%s%s%s", technique.tooltip.c_str(), gap, help);
            return changed;
        }
    };

    REGISTER_FIELD_EDITOR(ParamType::Techniques, TechniquesFieldEditor)

} // namespace vkBasalt
