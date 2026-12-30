#include "../field_editor.hpp"
#include "../number_field.hpp"
#include "../../../imgui/imgui.h"

namespace vkBasalt
{
    class IntFieldEditor : public FieldEditor
    {
    public:
        bool render(EffectParam& param) override
        {
            auto& p = static_cast<IntParam&>(param);
            if (p.items.empty())
                return renderNumberField(p, &p.value, &p.minValue, &p.maxValue, 1, p.step);

            std::string itemsStr;
            for (const auto& item : p.items)
                itemsStr += item + '\0';
            itemsStr += '\0';

            const bool changed = ImGui::Combo(p.label.c_str(), &p.value, itemsStr.c_str());
            return resetOnDoubleClick(p) || changed;
        }

        void resetToDefault(EffectParam& param) override
        {
            param.resetToDefault();
        }
    };

    REGISTER_FIELD_EDITOR(ParamType::Int, IntFieldEditor)

} // namespace vkBasalt
