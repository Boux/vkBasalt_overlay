#ifndef STAGES_HPP_INCLUDED
#define STAGES_HPP_INCLUDED

#include "vulkan_include.hpp"

namespace vkBasalt
{
    // Where the passes of an effect use their images
    constexpr VkPipelineStageFlags samplingStages =
        VK_PIPELINE_STAGE_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
    constexpr VkPipelineStageFlags stencilStages    = VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
    constexpr VkPipelineStageFlags attachmentStages = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | stencilStages;
} // namespace vkBasalt

#endif // STAGES_HPP_INCLUDED
