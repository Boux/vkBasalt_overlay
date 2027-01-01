#include "effects/passes/reshade_conversions.hpp"

#include <stdexcept>

namespace vkBasalt
{
    VkFormat convertReshadeFormat(reshadefx::effect::texture_format texFormat)
    {
        switch (texFormat)
        {
            case reshadefx::effect::texture_format::r8: return VK_FORMAT_R8_UNORM;
            case reshadefx::effect::texture_format::r16: return VK_FORMAT_R16_UNORM;
            case reshadefx::effect::texture_format::r16f: return VK_FORMAT_R16_SFLOAT;
            case reshadefx::effect::texture_format::r32i: return VK_FORMAT_R32_SINT;
            case reshadefx::effect::texture_format::r32u: return VK_FORMAT_R32_UINT;
            case reshadefx::effect::texture_format::r32f: return VK_FORMAT_R32_SFLOAT;
            case reshadefx::effect::texture_format::rg8: return VK_FORMAT_R8G8_UNORM;
            case reshadefx::effect::texture_format::rg16: return VK_FORMAT_R16G16_UNORM;
            case reshadefx::effect::texture_format::rg16f: return VK_FORMAT_R16G16_SFLOAT;
            case reshadefx::effect::texture_format::rg32f: return VK_FORMAT_R32G32_SFLOAT;
            case reshadefx::effect::texture_format::rgba8: return VK_FORMAT_R8G8B8A8_UNORM;
            case reshadefx::effect::texture_format::rgba16: return VK_FORMAT_R16G16B16A16_UNORM;
            case reshadefx::effect::texture_format::rgba16f: return VK_FORMAT_R16G16B16A16_SFLOAT;
            case reshadefx::effect::texture_format::rgba32i: return VK_FORMAT_R32G32B32A32_SINT;
            case reshadefx::effect::texture_format::rgba32u: return VK_FORMAT_R32G32B32A32_UINT;
            case reshadefx::effect::texture_format::rgba32f: return VK_FORMAT_R32G32B32A32_SFLOAT;
            case reshadefx::effect::texture_format::rgb10a2: return VK_FORMAT_A2R10G10B10_UNORM_PACK32;
            case reshadefx::effect::texture_format::rg11b10f: return VK_FORMAT_B10G11R11_UFLOAT_PACK32;
            default: throw std::runtime_error("the shader uses an unknown texture format");
        }
    }

    VkImageType convertReshadeImageType(reshadefx::effect::texture_type textureType)
    {
        switch (textureType)
        {
            case reshadefx::effect::texture_type::texture_1d: return VK_IMAGE_TYPE_1D;
            case reshadefx::effect::texture_type::texture_3d: return VK_IMAGE_TYPE_3D;
            default: return VK_IMAGE_TYPE_2D;
        }
    }

    VkImageViewType convertReshadeImageViewType(reshadefx::effect::texture_type textureType)
    {
        switch (textureType)
        {
            case reshadefx::effect::texture_type::texture_1d: return VK_IMAGE_VIEW_TYPE_1D;
            case reshadefx::effect::texture_type::texture_3d: return VK_IMAGE_VIEW_TYPE_3D;
            default: return VK_IMAGE_VIEW_TYPE_2D;
        }
    }

    VkCompareOp convertReshadeCompareOp(reshadefx::effect::stencil_func compareOp)
    {
        switch (compareOp)
        {
            case reshadefx::effect::stencil_func::never: return VK_COMPARE_OP_NEVER;
            case reshadefx::effect::stencil_func::less: return VK_COMPARE_OP_LESS;
            case reshadefx::effect::stencil_func::equal: return VK_COMPARE_OP_EQUAL;
            case reshadefx::effect::stencil_func::less_equal: return VK_COMPARE_OP_LESS_OR_EQUAL;
            case reshadefx::effect::stencil_func::greater: return VK_COMPARE_OP_GREATER;
            case reshadefx::effect::stencil_func::not_equal: return VK_COMPARE_OP_NOT_EQUAL;
            case reshadefx::effect::stencil_func::greater_equal: return VK_COMPARE_OP_GREATER_OR_EQUAL;
            case reshadefx::effect::stencil_func::always: return VK_COMPARE_OP_ALWAYS;
            default: return VK_COMPARE_OP_ALWAYS;
        }
    }

    VkStencilOp convertReshadeStencilOp(reshadefx::effect::stencil_op stencilOp)
    {
        switch (stencilOp)
        {
            case reshadefx::effect::stencil_op::zero: return VK_STENCIL_OP_ZERO;
            case reshadefx::effect::stencil_op::keep: return VK_STENCIL_OP_KEEP;
            case reshadefx::effect::stencil_op::replace: return VK_STENCIL_OP_REPLACE;
            case reshadefx::effect::stencil_op::increment_saturate: return VK_STENCIL_OP_INCREMENT_AND_CLAMP;
            case reshadefx::effect::stencil_op::decrement_saturate: return VK_STENCIL_OP_DECREMENT_AND_CLAMP;
            case reshadefx::effect::stencil_op::invert: return VK_STENCIL_OP_INVERT;
            case reshadefx::effect::stencil_op::increment: return VK_STENCIL_OP_INCREMENT_AND_WRAP;
            case reshadefx::effect::stencil_op::decrement: return VK_STENCIL_OP_DECREMENT_AND_WRAP;
            default: return VK_STENCIL_OP_KEEP;
        }
    }

    VkBlendOp convertReshadeBlendOp(reshadefx::effect::blend_op blendOp)
    {
        switch (blendOp)
        {
            case reshadefx::effect::blend_op::add: return VK_BLEND_OP_ADD;
            case reshadefx::effect::blend_op::subtract: return VK_BLEND_OP_SUBTRACT;
            case reshadefx::effect::blend_op::reverse_subtract: return VK_BLEND_OP_REVERSE_SUBTRACT;
            case reshadefx::effect::blend_op::min: return VK_BLEND_OP_MIN;
            case reshadefx::effect::blend_op::max: return VK_BLEND_OP_MAX;
            default: return VK_BLEND_OP_ADD;
        }
    }

    VkBlendFactor convertReshadeBlendFactor(reshadefx::effect::blend_factor blendFactor)
    {
        switch (blendFactor)
        {
            case reshadefx::effect::blend_factor::zero: return VK_BLEND_FACTOR_ZERO;
            case reshadefx::effect::blend_factor::one: return VK_BLEND_FACTOR_ONE;
            case reshadefx::effect::blend_factor::source_color: return VK_BLEND_FACTOR_SRC_COLOR;
            case reshadefx::effect::blend_factor::source_alpha: return VK_BLEND_FACTOR_SRC_ALPHA;
            case reshadefx::effect::blend_factor::one_minus_source_color: return VK_BLEND_FACTOR_ONE_MINUS_SRC_COLOR;
            case reshadefx::effect::blend_factor::one_minus_source_alpha: return VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
            case reshadefx::effect::blend_factor::dest_alpha: return VK_BLEND_FACTOR_DST_ALPHA;
            case reshadefx::effect::blend_factor::one_minus_dest_alpha: return VK_BLEND_FACTOR_ONE_MINUS_DST_ALPHA;
            case reshadefx::effect::blend_factor::dest_color: return VK_BLEND_FACTOR_DST_COLOR;
            case reshadefx::effect::blend_factor::one_minus_dest_color: return VK_BLEND_FACTOR_ONE_MINUS_DST_COLOR;
            default: return VK_BLEND_FACTOR_ZERO;
        }
    }

    VkPrimitiveTopology convertReshadeTopology(reshadefx::effect::primitive_topology topology)
    {
        switch (topology)
        {
            case reshadefx::effect::primitive_topology::point_list: return VK_PRIMITIVE_TOPOLOGY_POINT_LIST;
            case reshadefx::effect::primitive_topology::line_list: return VK_PRIMITIVE_TOPOLOGY_LINE_LIST;
            case reshadefx::effect::primitive_topology::line_strip: return VK_PRIMITIVE_TOPOLOGY_LINE_STRIP;
            case reshadefx::effect::primitive_topology::triangle_list: return VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
            case reshadefx::effect::primitive_topology::triangle_strip: return VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP;
            default: return VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        }
    }
} // namespace vkBasalt
