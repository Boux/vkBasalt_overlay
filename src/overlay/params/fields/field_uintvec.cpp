#include "../field_editor.hpp"
#include "../number_field.hpp"

namespace vkBasalt
{
    class UintVecFieldEditor : public FieldEditor
    {
    public:
        bool render(EffectParam& param) override
        {
            auto& p = static_cast<UintVecParam&>(param);
            return renderNumberField(p, p.value, p.minValue, p.maxValue, p.componentCount, p.step);
        }

        void resetToDefault(EffectParam& param) override
        {
            param.resetToDefault();
        }
    };

    REGISTER_FIELD_EDITOR(ParamType::UintVec, UintVecFieldEditor)

} // namespace vkBasalt
