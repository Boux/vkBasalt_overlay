#include "../field_editor.hpp"
#include "../number_field.hpp"

namespace vkBasalt
{
    class FloatFieldEditor : public FieldEditor
    {
    public:
        bool render(EffectParam& param) override
        {
            auto& p = static_cast<FloatParam&>(param);
            return renderNumberField(p, &p.value, &p.minValue, &p.maxValue, 1, p.step);
        }

        void resetToDefault(EffectParam& param) override
        {
            param.resetToDefault();
        }
    };

    REGISTER_FIELD_EDITOR(ParamType::Float, FloatFieldEditor)

} // namespace vkBasalt
