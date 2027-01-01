#include "../field_editor.hpp"
#include "../number_field.hpp"

#include <algorithm>
#include <cmath>

#include "imgui/imgui.h"

namespace vkBasalt
{
    namespace
    {
        constexpr float COLOR_STEPS = 1000.0f; // More digits don't fit into the sliders

        // Shows the color and opens the color picker
        bool renderColorButton(FloatVecParam& p)
        {
            const bool   hasAlpha = p.componentCount == 4;
            const int    flags    = hasAlpha ? ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_AlphaPreviewHalf : int(ImGuiColorEditFlags_NoAlpha);
            const ImVec4 color    = ImVec4(p.value[0], p.value[1], p.value[2], hasAlpha ? p.value[3] : 1.0f);
            if (ImGui::ColorButton("##color", color, flags))
                ImGui::OpenPopup("##picker");
            if (!ImGui::BeginPopup("##picker"))
                return false;

            const bool isPicked   = ImGui::ColorPicker4("##color", p.value, flags);
            const bool isFinished = ImGui::IsItemDeactivatedAfterEdit();
            ImGui::EndPopup();

            // Not earlier, the color picker would lose the hue of dark colors
            if (isFinished)
                std::for_each_n(p.value, p.componentCount, [](float& value) { value = std::round(value * COLOR_STEPS) / COLOR_STEPS; });
            return isPicked || isFinished;
        }

        bool renderColorField(FloatVecParam& p)
        {
            const float spacing      = ImGui::GetStyle().ItemInnerSpacing.x;
            const float numbersWidth = ImGui::CalcItemWidth() - ImGui::GetFrameHeight() - spacing;
            const bool  isPicked     = renderColorButton(p);
            ImGui::SameLine(0.0f, spacing);
            ImGui::SetNextItemWidth(numbersWidth);
            return renderNumberField(p, p.value, p.minValue, p.maxValue, p.componentCount, p.step) || isPicked;
        }
    } // anonymous namespace

    class FloatVecFieldEditor : public FieldEditor
    {
    public:
        bool render(EffectParam& param) override
        {
            auto& p = static_cast<FloatVecParam&>(param);
            if (p.uiType == "color" && p.componentCount >= 3)
                return renderColorField(p);
            return renderNumberField(p, p.value, p.minValue, p.maxValue, p.componentCount, p.step);
        }

        void resetToDefault(EffectParam& param) override
        {
            param.resetToDefault();
        }
    };

    REGISTER_FIELD_EDITOR(ParamType::FloatVec, FloatVecFieldEditor)

} // namespace vkBasalt
