#ifndef RESHADE_CONVERSIONS_HPP_INCLUDED
#define RESHADE_CONVERSIONS_HPP_INCLUDED

#include "reshade/effect_module.hpp"
#include "vulkan_include.hpp"

namespace vkBasalt
{
    // Throws if it doesn't know the format
    VkFormat            convertReshadeFormat(reshadefx::effect::texture_format texFormat);
    VkImageType         convertReshadeImageType(reshadefx::effect::texture_type textureType);
    VkImageViewType     convertReshadeImageViewType(reshadefx::effect::texture_type textureType);
    VkCompareOp         convertReshadeCompareOp(reshadefx::effect::stencil_func compareOp);
    VkStencilOp         convertReshadeStencilOp(reshadefx::effect::stencil_op stencilOp);
    VkBlendOp           convertReshadeBlendOp(reshadefx::effect::blend_op blendOp);
    VkBlendFactor       convertReshadeBlendFactor(reshadefx::effect::blend_factor blendFactor);
    VkPrimitiveTopology convertReshadeTopology(reshadefx::effect::primitive_topology topology);
} // namespace vkBasalt

#endif // RESHADE_CONVERSIONS_HPP_INCLUDED
