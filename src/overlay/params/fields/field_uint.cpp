#include "../field_editor.hpp"
#include "../items_field.hpp"
#include "../number_field.hpp"

namespace vkBasalt
{
    class UintFieldEditor : public FieldEditor
    {
    public:
        bool render(EffectParam& param) override
        {
            auto& p = static_cast<UintParam&>(param);
            if (p.items.empty())
                return renderNumberField(p, &p.value, &p.minValue, &p.maxValue, 1, p.step);

            int        value   = static_cast<int>(p.value);
            const bool changed = renderItemsField(p.label, value, p.items);
            p.value            = static_cast<uint32_t>(value);
            return resetOnDoubleClick(p) || changed;
        }

        void resetToDefault(EffectParam& param) override
        {
            param.resetToDefault();
        }
    };

    REGISTER_FIELD_EDITOR(ParamType::Uint, UintFieldEditor)

} // namespace vkBasalt
