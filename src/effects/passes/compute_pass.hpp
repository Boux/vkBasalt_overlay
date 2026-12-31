#ifndef COMPUTE_PASS_HPP_INCLUDED
#define COMPUTE_PASS_HPP_INCLUDED

#include <vector>

#include "logical_device.hpp"
#include "reshade/effect_module.hpp"
#include "vulkan_include.hpp"

namespace vkBasalt
{
    struct ComputePassInfo
    {
        const reshadefx::effect::pass& pass;
        std::vector<VkImage>           writtenImages;
        VkShaderModule                 shader;
        const VkSpecializationInfo&    constants;
        VkPipelineLayout               pipelineLayout;
    };

    // A pass of a ReShade shader that writes to textures with a compute shader. It lets the passes after it wait.
    class ComputePass
    {
    public:
        // Throws if it fails
        ComputePass(LogicalDevice* pLogicalDevice, const ComputePassInfo& info);
        ComputePass(const ComputePass&) = delete;
        ~ComputePass();

        // The descriptor sets have to be bound, and the written images have to be in VK_IMAGE_LAYOUT_GENERAL
        void record(VkCommandBuffer commandBuffer) const;

    private:
        LogicalDevice*                    pLogicalDevice;
        VkExtent3D                        groupCount;
        std::vector<VkImageMemoryBarrier> barriers;  // One for each written image
        VkPipeline                        pipeline = VK_NULL_HANDLE;
    };
} // namespace vkBasalt

#endif // COMPUTE_PASS_HPP_INCLUDED
