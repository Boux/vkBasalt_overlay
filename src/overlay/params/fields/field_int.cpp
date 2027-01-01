#include "../field_editor.hpp"
#include "../items_field.hpp"
#include "../number_field.hpp"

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

            const bool changed = renderItemsField(p.label, p.value, p.items);
            return resetOnDoubleClick(p) || changed;
        }

        void resetToDefault(EffectParam& param) override
        {
            param.resetToDefault();
        }
    };

    REGISTER_FIELD_EDITOR(ParamType::Int, IntFieldEditor)

} // namespace vkBasalt
