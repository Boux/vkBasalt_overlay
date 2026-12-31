#include "effects/passes/compute_pass.hpp"

#include <algorithm>
#include <iterator>

#include "effects/passes/stages.hpp"

namespace vkBasalt
{
    namespace
    {
        VkImageMemoryBarrier getBarrier(VkImage image)
        {
            return {.sType               = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
                    .srcAccessMask       = VK_ACCESS_SHADER_WRITE_BIT,
                    .dstAccessMask       = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_TRANSFER_READ_BIT,
                    .oldLayout           = VK_IMAGE_LAYOUT_GENERAL,
                    .newLayout           = VK_IMAGE_LAYOUT_GENERAL,
                    .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
                    .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
                    .image               = image,
                    .subresourceRange    = {VK_IMAGE_ASPECT_COLOR_BIT, 0, VK_REMAINING_MIP_LEVELS, 0, 1}};
        }
    } // namespace

    ComputePass::ComputePass(LogicalDevice* pLogicalDevice, const ComputePassInfo& info)
        : pLogicalDevice(pLogicalDevice), groupCount{info.pass.viewport_width, info.pass.viewport_height, info.pass.viewport_dispatch_z}
    {
        std::transform(info.writtenImages.begin(), info.writtenImages.end(), std::back_inserter(barriers), getBarrier);

        VkComputePipelineCreateInfo createInfo = {};
        createInfo.sType                       = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
        createInfo.stage.sType                 = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        createInfo.stage.stage                 = VK_SHADER_STAGE_COMPUTE_BIT;
        createInfo.stage.module                = info.shader;
        createInfo.stage.pName                 = info.pass.cs_entry_point.c_str();
        createInfo.stage.pSpecializationInfo   = &info.constants;
        createInfo.layout                      = info.pipelineLayout;
        createInfo.basePipelineIndex           = -1;

        const VkResult result =
            pLogicalDevice->vkd.CreateComputePipelines(pLogicalDevice->device, VK_NULL_HANDLE, 1, &createInfo, nullptr, &pipeline);
        throwIfFailed(result, "create the pipeline for " + info.pass.cs_entry_point);
    }

    ComputePass::~ComputePass()
    {
        pLogicalDevice->vkd.DestroyPipeline(pLogicalDevice->device, pipeline, nullptr);
    }

    void ComputePass::record(VkCommandBuffer commandBuffer) const
    {
        pLogicalDevice->vkd.CmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline);
        pLogicalDevice->vkd.CmdDispatch(commandBuffer, groupCount.width, groupCount.height, groupCount.depth);
        pLogicalDevice->vkd.CmdPipelineBarrier(commandBuffer,
                                               VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                                               samplingStages | VK_PIPELINE_STAGE_TRANSFER_BIT,
                                               0,
                                               0,
                                               nullptr,
                                               0,
                                               nullptr,
                                               barriers.size(),
                                               barriers.data());
    }
} // namespace vkBasalt
