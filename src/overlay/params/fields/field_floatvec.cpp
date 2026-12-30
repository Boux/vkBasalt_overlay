#include "../field_editor.hpp"
#include "../number_field.hpp"

namespace vkBasalt
{
    class FloatVecFieldEditor : public FieldEditor
    {
    public:
        bool render(EffectParam& param) override
        {
            auto& p = static_cast<FloatVecParam&>(param);
            return renderNumberField(p, p.value, p.minValue, p.maxValue, p.componentCount, p.step);
        }

        void resetToDefault(EffectParam& param) override
        {
            param.resetToDefault();
        }
    };

    REGISTER_FIELD_EDITOR(ParamType::FloatVec, FloatVecFieldEditor)

} // namespace vkBasalt
