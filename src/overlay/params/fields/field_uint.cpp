#include "../field_editor.hpp"
#include "../number_field.hpp"

namespace vkBasalt
{
    class UintFieldEditor : public FieldEditor
    {
    public:
        bool render(EffectParam& param) override
        {
            auto& p = static_cast<UintParam&>(param);
            return renderNumberField(p, &p.value, &p.minValue, &p.maxValue, 1, p.step);
        }

        void resetToDefault(EffectParam& param) override
        {
            param.resetToDefault();
        }
    };

    REGISTER_FIELD_EDITOR(ParamType::Uint, UintFieldEditor)

} // namespace vkBasalt
