#ifndef PARAM_LIST_HPP_INCLUDED
#define PARAM_LIST_HPP_INCLUDED

#include <vector>

#include "effects/params/effect_param.hpp"

namespace vkBasalt
{
    // All options of an effect, in the groups and with the help texts of the shader. Returns true if a value changed.
    bool renderParamList(const std::vector<EffectParam*>& params);
} // namespace vkBasalt

#endif // PARAM_LIST_HPP_INCLUDED
