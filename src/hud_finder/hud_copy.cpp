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

    HudCopy::HudCopy(LogicalDevice*                     pLogicalDevice,
                     const HudSpot&                     spot,
                     VkFormat                           swapchainFormat,
                     bool                               needsCopyAfterHud,
                     std::unique_ptr<const HudCanvas>   pCanvas,
                     std::shared_ptr<const MaskedInput> pMaskedInput)
        : spot(spot), pLogicalDevice(pLogicalDevice), format(getCopyFormat(spot.format, swapchainFormat)), pCanvas(std::move(pCanvas)),
          pMaskedInput(std::move(pMaskedInput))
    {
        try
        {
            if (!this->pMaskedInput)
                createOwnImages();
            if (needsCopyAfterHud)
                createSmallImage();
        }
        catch (...)
        {
            destroyImages();
            throw;
        }

        for (HudCopyPlace place : {BEFORE_HUD, AFTER_COVER})
        {
            if (isInMaskedInput(place))
                images[place] = this->pMaskedInput->getImages()[MaskedInput::getIndex(place)];
        }
    }

    void HudCopy::createOwnImages()
    {
        const std::vector<VkImage> newImages =
            createImages(pLogicalDevice,
                         2,
                         {spot.extent.width, spot.extent.height, 1},
                         format,
                         VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                         VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
                         memory);
        images[BEFORE_HUD]  = newImages[0];
        images[AFTER_COVER] = newImages[1];
    }

    void HudCopy::createSmallImage()
    {
        // Blits convert the colors between sRGB and UNORM, so this has to be the same kind as the game's image
        images[AFTER_HUD] = createImages(pLogicalDevice,
                                         1,
                                         {SMALL_SIZE, SMALL_SIZE, 1},
                                         isSRGB(spot.format) ? VK_FORMAT_R8G8B8A8_SRGB : VK_FORMAT_R8G8B8A8_UNORM,
                                         VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
                                         VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
                                         smallMemory)
                                .front();
    }

    HudCopy::~HudCopy()
    {
        destroyImages();
    }

    void HudCopy::destroyImages()
    {
        for (HudCopyPlace place : {BEFORE_HUD, AFTER_COVER, AFTER_HUD})
        {
            if (!isInMaskedInput(place))
                pLogicalDevice->vkd.DestroyImage(pLogicalDevice->device, images[place], nullptr);
        }
        pLogicalDevice->vkd.FreeMemory(pLogicalDevice->device, memory, nullptr);
        pLogicalDevice->vkd.FreeMemory(pLogicalDevice->device, smallMemory, nullptr);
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

    void HudCopy::record(VkCommandBuffer commandBuffer, const RecordedTarget& source, HudCopyPlace place) const
    {
        constexpr VkPipelineStageFlags DEPTH_STAGES     = VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
        constexpr VkPipelineStageFlags ATTACHMENT_STAGES = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | DEPTH_STAGES;

        const VkImageLayout layout       = source.finalLayout;
        const VkImageLayout sourceLayout = layout == VK_IMAGE_LAYOUT_GENERAL ? layout : VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;

        // The end of a render pass can change the layout after the color stage, and the game can read the image without
        // another barrier after that
        const bool                 isRenderPass = !source.view;
        const VkPipelineStageFlags stagesBefore = isRenderPass ? VK_PIPELINE_STAGE_ALL_COMMANDS_BIT : VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        const VkPipelineStageFlags stagesAfter  = isRenderPass ? VK_PIPELINE_STAGE_ALL_COMMANDS_BIT : ATTACHMENT_STAGES;
        const VkAccessFlags        accessAfter  = isRenderPass ? VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT
                                                               : VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;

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
                                               stagesBefore | VK_PIPELINE_STAGE_TRANSFER_BIT,
                                               VK_PIPELINE_STAGE_TRANSFER_BIT,
                                               0,
                                               0,
                                               nullptr,
                                               0,
                                               nullptr,
                                               std::size(before),
                                               before);

        copyColors(commandBuffer, source, sourceLayout, place);

        // The game's pass can continue after this, so it also has to wait for its own earlier draws
        VkMemoryBarrier depthBarrier = {};
        depthBarrier.sType           = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
        depthBarrier.srcAccessMask   = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        depthBarrier.dstAccessMask   = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;

        sourceBarrier.srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
        sourceBarrier.dstAccessMask = accessAfter;
        sourceBarrier.oldLayout     = sourceLayout;
        sourceBarrier.newLayout     = layout;

        copyBarrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        copyBarrier.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
        copyBarrier.oldLayout     = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        copyBarrier.newLayout     = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;

        const VkImageMemoryBarrier after[] = {sourceBarrier, copyBarrier};
        pLogicalDevice->vkd.CmdPipelineBarrier(commandBuffer,
                                               VK_PIPELINE_STAGE_TRANSFER_BIT | DEPTH_STAGES,
                                               VK_PIPELINE_STAGE_TRANSFER_BIT | stagesAfter,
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

    void HudCopy::copyColors(VkCommandBuffer commandBuffer, const RecordedTarget& source, VkImageLayout sourceLayout, HudCopyPlace place) const
    {
        const VkImageSubresourceLayers from = {VK_IMAGE_ASPECT_COLOR_BIT, 0, source.arrayLayer, 1};
        const VkImageSubresourceLayers to   = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};

        // The order of the color channels can be different
        if (isInMaskedInput(place) || place == AFTER_HUD)
        {
            const VkOffset3D  end    = {(int32_t) spot.extent.width, (int32_t) spot.extent.height, 1};
            const VkImageBlit region = {from, {{}, end}, to, {{}, place == AFTER_HUD ? VkOffset3D{SMALL_SIZE, SMALL_SIZE, 1} : end}};
            pLogicalDevice->vkd.CmdBlitImage(
                commandBuffer, source.image->handle, sourceLayout, images[place], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region, VK_FILTER_NEAREST);
            return;
        }

        const VkImageCopy region = {from, {}, to, {}, {spot.extent.width, spot.extent.height, 1}};
        pLogicalDevice->vkd.CmdCopyImage(
            commandBuffer, source.image->handle, sourceLayout, images[place], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
    }
} // namespace vkBasalt
