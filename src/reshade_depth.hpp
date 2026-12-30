#ifndef RESHADE_DEPTH_HPP_INCLUDED
#define RESHADE_DEPTH_HPP_INCLUDED

#include "reshade/effect_module.hpp"

namespace vkBasalt
{
    // Whether the technique that we run reads the game's depth. Almost every shader declares the depth texture,
    // because it's in ReShade.fxh, so this looks for the code that uses it.
    bool readsDepth(const reshadefx::module& module);

} // namespace vkBasalt

#endif // RESHADE_DEPTH_HPP_INCLUDED
