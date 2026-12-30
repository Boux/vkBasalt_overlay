#ifndef NUMBER_FIELD_HPP_INCLUDED
#define NUMBER_FIELD_HPP_INCLUDED

#include "effects/params/effect_param.hpp"

namespace vkBasalt
{
    // Call every frame after ImGui::NewFrame. While Shift is held, sliders follow the mouse more slowly.
    void updateSliderPrecision();

    // One slider for each value of the parameter. A right click turns it into a text field.
    // T is float, int or uint32_t. Returns true if a value changed.
    template<typename T>
    bool renderNumberField(EffectParam& param, T* values, const T* minValues, const T* maxValues, uint32_t count, float step);
} // namespace vkBasalt

#endif // NUMBER_FIELD_HPP_INCLUDED
