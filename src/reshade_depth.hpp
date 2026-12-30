#ifndef RESHADE_DEPTH_HPP_INCLUDED
#define RESHADE_DEPTH_HPP_INCLUDED

#include "reshade/effect_module.hpp"

namespace vkBasalt
{
    // Whether a technique of the module reads the game's depth. Almost every shader declares the depth texture,
    // because it's in ReShade.fxh, so this looks for the code that uses it.
    bool readsDepth(const reshadefx::module& module, const reshadefx::technique_info& technique);

} // namespace vkBasalt

#endif // RESHADE_DEPTH_HPP_INCLUDED
