#include "hud_finder/hud_copy.hpp"

#include <algorithm>
#include <iterator>

#include "format.hpp"
#include "image.hpp"

namespace vkBasalt
{
    namespace
    {
        // Blits convert the colors between sRGB and UNORM, so both sides have to be the same kind
        VkFormat getCopyFormat(VkFormat format, VkFormat swapchainFormat)
        {
            return isSRGB(swapchainFormat) ? convertToSRGB(format) : convertToUNORM(format);
        }
    } // namespace

    bool canCopyColors(VkFormat format, VkFormat swapchainFormat)
    {
        return isSRGB(getCopyFormat(format, swapchainFormat)) == isSRGB(swapchainFormat);
    }

    HudSpot HudSpot::get(const ImageHistory& history)
    {
        return {history.coverShader, history.image->extent, history.image->format, history.hudFormat};
    }

    bool HudSpot::isIn(const RecordedImage& image) const
    {
        return image.extent.width == extent.width && image.extent.height == extent.height && image.format == format;
    }

    bool HudSpot::operator==(const HudSpot& other) const
    {
        return coverShader == other.coverShader && extent.width == other.extent.width && extent.height == other.extent.height
               && format == other.format && hudFormat == other.hudFormat;
    }

    HudCopy::HudCopy(LogicalDevice*                   pLogicalDevice,
                     const HudSpot&                   spot,
                     const std::vector<HudCopyPlace>& places,
                     VkFormat                         swapchainFormat,
                     std::unique_ptr<const HudCanvas> pCanvas)
        : spot(spot), format(getCopyFormat(spot.format, swapchainFormat)), pLogicalDevice(pLogicalDevice), pCanvas(std::move(pCanvas))
    {
        const std::vector<VkImage> newImages =
            createImages(pLogicalDevice,
                         places.size(),
                         {spot.extent.width, spot.extent.height, 1},
                         format,
                         VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                         VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
                         memory);
        for (size_t i = 0; i < places.size(); i++)
            images[places[i]] = newImages[i];
    }

    HudCopy::~HudCopy()
    {
        for (VkImage image : images)
            pLogicalDevice->vkd.DestroyImage(pLogicalDevice->device, image, nullptr);
        pLogicalDevice->vkd.FreeMemory(pLogicalDevice->device, memory, nullptr);
    }

    void HudCopy::addHudImage(const RecordedImage& image)
    {
        if (!isHudImage(image))
            hudImageIds[nextHudImageId++ % hudImageIds.size()] = image.id;
    }

    bool HudCopy::isHudImage(const RecordedImage& image) const
    {
        return std::find(hudImageIds.begin(), hudImageIds.end(), image.id) != hudImageIds.end();
    }

    void HudCopy::record(VkCommandBuffer commandBuffer, const RecordedTarget& source, VkImageLayout layout, HudCopyPlace place) const
    {
        constexpr VkPipelineStageFlags DEPTH_STAGES     = VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
        constexpr VkPipelineStageFlags ATTACHMENT_STAGES = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | DEPTH_STAGES;

        const VkImageLayout sourceLayout = layout == VK_IMAGE_LAYOUT_GENERAL ? layout : VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;

        VkImageMemoryBarrier sourceBarrier = {};
        sourceBarrier.sType                = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        sourceBarrier.srcAccessMask        = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        sourceBarrier.dstAccessMask        = VK_ACCESS_TRANSFER_READ_BIT;
        sourceBarrier.oldLayout            = layout;
        sourceBarrier.newLayout            = sourceLayout;
        sourceBarrier.srcQueueFamilyIndex  = VK_QUEUE_FAMILY_IGNORED;
        sourceBarrier.dstQueueFamilyIndex  = VK_QUEUE_FAMILY_IGNORED;
        sourceBarrier.image                = source.image->handle;
        sourceBarrier.subresourceRange     = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, source.arrayLayer, 1};

        VkImageMemoryBarrier copyBarrier = sourceBarrier;
        copyBarrier.srcAccessMask        = 0;
        copyBarrier.dstAccessMask        = VK_ACCESS_TRANSFER_WRITE_BIT;
        copyBarrier.oldLayout            = VK_IMAGE_LAYOUT_UNDEFINED;
        copyBarrier.newLayout            = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        copyBarrier.image                = images[place];
        copyBarrier.subresourceRange     = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};

        // The transfer stage waits for vkBasalt to finish reading the last copy
        const VkImageMemoryBarrier before[] = {sourceBarrier, copyBarrier};
        pLogicalDevice->vkd.CmdPipelineBarrier(commandBuffer,
                                               VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT,
                                               VK_PIPELINE_STAGE_TRANSFER_BIT,
                                               0,
                                               0,
                                               nullptr,
                                               0,
                                               nullptr,
                                               std::size(before),
                                               before);

        VkImageCopy region    = {};
        region.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, source.arrayLayer, 1};
        region.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        region.extent         = {spot.extent.width, spot.extent.height, 1};
        pLogicalDevice->vkd.CmdCopyImage(
            commandBuffer, source.image->handle, sourceLayout, images[place], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);

        // The game's pass can continue after this, so it also has to wait for its own earlier draws
        VkMemoryBarrier depthBarrier = {};
        depthBarrier.sType           = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
        depthBarrier.srcAccessMask   = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        depthBarrier.dstAccessMask   = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;

        sourceBarrier.srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
        sourceBarrier.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        sourceBarrier.oldLayout     = sourceLayout;
        sourceBarrier.newLayout     = layout;

        copyBarrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        copyBarrier.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
        copyBarrier.oldLayout     = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        copyBarrier.newLayout     = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;

        const VkImageMemoryBarrier after[] = {sourceBarrier, copyBarrier};
        pLogicalDevice->vkd.CmdPipelineBarrier(commandBuffer,
                                               VK_PIPELINE_STAGE_TRANSFER_BIT | DEPTH_STAGES,
                                               VK_PIPELINE_STAGE_TRANSFER_BIT | ATTACHMENT_STAGES,
                                               0,
                                               1,
                                               &depthBarrier,
                                               0,
                                               nullptr,
                                               std::size(after),
                                               after);

        if (pCanvas && place != AFTER_HUD)
            pCanvas->clear(commandBuffer);
    }
} // namespace vkBasalt
