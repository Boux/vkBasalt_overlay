#include "hud_finder/hud_canvas.hpp"

#include <array>

#include "image.hpp"
#include "image_view.hpp"

namespace vkBasalt
{
    namespace
    {
        // Same as GREY in hud_canvas.frag.glsl. White would hide how bright the elements are that only add light
        constexpr std::array<VkClearColorValue, HudCanvas::IMAGE_COUNT> CLEAR_COLORS = {{{{0.0f, 0.0f, 0.0f, 1.0f}}, {{0.5f, 0.5f, 0.5f, 1.0f}}}};
    } // namespace

    HudCanvas::HudCanvas(LogicalDevice* pLogicalDevice, VkExtent2D extent, VkFormat format) : format(format), pLogicalDevice(pLogicalDevice)
    {
        images = createImages(pLogicalDevice,
                              IMAGE_COUNT,
                              {extent.width, extent.height, 1},
                              format,
                              VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                              VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
                              memory);
        views  = createImageViews(pLogicalDevice, format, images);
    }

    HudCanvas::~HudCanvas()
    {
        for (VkImageView view : views)
            pLogicalDevice->vkd.DestroyImageView(pLogicalDevice->device, view, nullptr);
        for (VkImage image : images)
            pLogicalDevice->vkd.DestroyImage(pLogicalDevice->device, image, nullptr);
        pLogicalDevice->vkd.FreeMemory(pLogicalDevice->device, memory, nullptr);
    }

    void HudCanvas::clear(VkCommandBuffer commandBuffer) const
    {
        std::array<VkImageMemoryBarrier, IMAGE_COUNT> barriers = {};
        for (uint32_t i = 0; i < IMAGE_COUNT; i++)
        {
            barriers[i].sType               = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
            barriers[i].srcAccessMask       = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
            barriers[i].dstAccessMask       = VK_ACCESS_TRANSFER_WRITE_BIT;
            barriers[i].oldLayout           = VK_IMAGE_LAYOUT_UNDEFINED;
            barriers[i].newLayout           = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
            barriers[i].srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            barriers[i].dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            barriers[i].image               = images[i];
            barriers[i].subresourceRange    = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        }
        // HudMaskEffect lets this stage wait until it's done with the last frame
        pLogicalDevice->vkd.CmdPipelineBarrier(commandBuffer,
                                               VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                                               VK_PIPELINE_STAGE_TRANSFER_BIT,
                                               0,
                                               0,
                                               nullptr,
                                               0,
                                               nullptr,
                                               barriers.size(),
                                               barriers.data());

        for (uint32_t i = 0; i < IMAGE_COUNT; i++)
            pLogicalDevice->vkd.CmdClearColorImage(
                commandBuffer, images[i], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &CLEAR_COLORS[i], 1, &barriers[i].subresourceRange);

        for (VkImageMemoryBarrier& barrier : barriers)
        {
            barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            barrier.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
            barrier.oldLayout     = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
            barrier.newLayout     = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        }
        pLogicalDevice->vkd.CmdPipelineBarrier(commandBuffer,
                                               VK_PIPELINE_STAGE_TRANSFER_BIT,
                                               VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                                               0,
                                               0,
                                               nullptr,
                                               0,
                                               nullptr,
                                               barriers.size(),
                                               barriers.data());
    }

    bool canDrawAgain(VkStencilOp failOp, VkStencilOp passOp, VkStencilOp depthFailOp, VkCompareOp compareOp)
    {
        if (failOp != VK_STENCIL_OP_KEEP || depthFailOp != VK_STENCIL_OP_KEEP)
            return false;
        if (passOp == VK_STENCIL_OP_KEEP)
            return true;

        // Writes the same value again, and still passes the second time
        return passOp == VK_STENCIL_OP_REPLACE && (compareOp == VK_COMPARE_OP_ALWAYS || compareOp == VK_COMPARE_OP_EQUAL);
    }
} // namespace vkBasalt
