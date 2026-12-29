#include "effect_blit.hpp"

namespace vkBasalt
{
    BlitEffect::BlitEffect(
        LogicalDevice* pLogicalDevice, VkImage inputImage, VkExtent2D imageExtent, std::vector<VkImage> outputImages, bool isFlipped)
        : pLogicalDevice(pLogicalDevice), inputImage(inputImage), imageExtent(imageExtent), outputImages(std::move(outputImages)),
          isFlipped(isFlipped)
    {
    }

    void BlitEffect::applyEffect(uint32_t imageIndex, VkCommandBuffer commandBuffer)
    {
        VkImageMemoryBarrier barrier = {};
        barrier.sType                = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        barrier.dstAccessMask        = VK_ACCESS_TRANSFER_WRITE_BIT;
        barrier.oldLayout            = VK_IMAGE_LAYOUT_UNDEFINED;
        barrier.newLayout            = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        barrier.srcQueueFamilyIndex  = VK_QUEUE_FAMILY_IGNORED;
        barrier.dstQueueFamilyIndex  = VK_QUEUE_FAMILY_IGNORED;
        barrier.image                = outputImages[imageIndex];
        barrier.subresourceRange     = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        pLogicalDevice->vkd.CmdPipelineBarrier(
            commandBuffer, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &barrier);

        const VkImageSubresourceLayers layers = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        const int32_t                  width  = imageExtent.width;
        const int32_t                  height = imageExtent.height;
        const int32_t                  top    = isFlipped ? height : 0;
        const VkImageBlit              region = {layers, {{0, top, 0}, {width, height - top, 1}}, layers, {{}, {width, height, 1}}};
        pLogicalDevice->vkd.CmdBlitImage(commandBuffer,
                                         inputImage,
                                         VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                                         outputImages[imageIndex],
                                         VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                                         1,
                                         &region,
                                         VK_FILTER_NEAREST);

        barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        barrier.dstAccessMask = 0;
        barrier.oldLayout     = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        barrier.newLayout     = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
        pLogicalDevice->vkd.CmdPipelineBarrier(
            commandBuffer, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 1, &barrier);
    }
} // namespace vkBasalt
