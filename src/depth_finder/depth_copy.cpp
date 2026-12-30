#include "depth_finder/depth_copy.hpp"

#include "format.hpp"
#include "image.hpp"
#include "image_view.hpp"

namespace vkBasalt
{
    namespace
    {
        // The effects, and recordMove
        constexpr VkPipelineStageFlags READING_STAGES =
            VK_PIPELINE_STAGE_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT;
    } // namespace

    const DepthCopy::Writing DepthCopy::TRANSFER = {
        VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL};

    // Vulkan resolves depth in the color stage too
    const DepthCopy::Writing DepthCopy::RESOLVE = {
        VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};

    DepthCopy::DepthCopy(LogicalDevice* pLogicalDevice, VkExtent2D extent, VkFormat format)
        : pLogicalDevice(pLogicalDevice), extent(extent), format(format)
    {
        images = createImages(pLogicalDevice,
                              DEPTH_COPY_PLACE_COUNT,
                              {extent.width, extent.height, 1},
                              format,
                              VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_SAMPLED_BIT
                                  | VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
                              VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
                              memory);
        views  = createImageViews(pLogicalDevice, format, images, VK_IMAGE_VIEW_TYPE_2D, VK_IMAGE_ASPECT_DEPTH_BIT);
    }

    DepthCopy::~DepthCopy()
    {
        for (VkImageView view : views)
            pLogicalDevice->vkd.DestroyImageView(pLogicalDevice->device, view, nullptr);
        for (VkImage image : images)
            pLogicalDevice->vkd.DestroyImage(pLogicalDevice->device, image, nullptr);
        pLogicalDevice->vkd.FreeMemory(pLogicalDevice->device, memory, nullptr);
    }

    bool DepthCopy::canRead(const RecordedTarget& target)
    {
        // TODO resolve the depth of vkCmdBeginRenderPass too, that needs a render pass because the game might not have
        // turned on dynamic rendering
        return target.image->isMultisampled ? target.view != VK_NULL_HANDLE : target.image->canBeCopied;
    }

    bool DepthCopy::hasShapeOf(const RecordedImage& image) const
    {
        return image.format == format && image.extent.width == extent.width && image.extent.height == extent.height;
    }

    void DepthCopy::record(VkCommandBuffer       commandBuffer,
                           const RecordedTarget& source,
                           VkImageAspectFlags    layoutAspects,
                           DepthCopyPlace        place) const
    {
        const bool          isResolve  = source.image->isMultisampled;
        const Writing&      writing    = isResolve ? RESOLVE : TRANSFER;
        const VkImageLayout layout     = source.finalLayout;
        const VkImageLayout readLayout = isResolve || layout == VK_IMAGE_LAYOUT_GENERAL ? layout : VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;

        // A resolve also loads the depth like any other pass
        const VkPipelineStageFlags readStages = isResolve ? writing.stage | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT : writing.stage;
        const VkAccessFlags        readAccess =
            isResolve ? VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT : VK_ACCESS_TRANSFER_READ_BIT;

        VkImageMemoryBarrier barrier = {};
        barrier.sType                = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        barrier.srcAccessMask        = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        barrier.dstAccessMask        = readAccess;
        barrier.oldLayout            = layout;
        barrier.newLayout            = readLayout;
        barrier.srcQueueFamilyIndex  = VK_QUEUE_FAMILY_IGNORED;
        barrier.dstQueueFamilyIndex  = VK_QUEUE_FAMILY_IGNORED;
        barrier.image                = source.image->handle;
        barrier.subresourceRange     = {layoutAspects, 0, 1, source.arrayLayer, 1};

        // All stages, because the end of a render pass can change the layout after the depth stages
        pLogicalDevice->vkd.CmdPipelineBarrier(
            commandBuffer, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, readStages, 0, 0, nullptr, 0, nullptr, 1, &barrier);

        startWriting(commandBuffer, place, writing);
        if (isResolve)
            resolveFrom(commandBuffer, source, place);
        else
            copyFrom(commandBuffer, source.image->handle, readLayout, source.arrayLayer, place);
        stopWriting(commandBuffer, place, writing);

        // The game's next barrier only waits for its own pass, and other images can use the same memory after that
        barrier.srcAccessMask = 0;
        barrier.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
        barrier.oldLayout     = readLayout;
        barrier.newLayout     = layout;
        pLogicalDevice->vkd.CmdPipelineBarrier(
            commandBuffer, readStages, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 1, &barrier);
    }

    void DepthCopy::recordMove(VkCommandBuffer commandBuffer) const
    {
        startWriting(commandBuffer, FROM_START, TRANSFER);
        copyFrom(commandBuffer, images[FROM_MIDDLE], VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, 0, FROM_START);
        stopWriting(commandBuffer, FROM_START, TRANSFER);
    }

    void DepthCopy::recordClear(VkCommandBuffer commandBuffer, float depth) const
    {
        const VkClearDepthStencilValue value = {depth, 0};
        const VkImageSubresourceRange  range = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1};

        startWriting(commandBuffer, FROM_START, TRANSFER);
        pLogicalDevice->vkd.CmdClearDepthStencilImage(
            commandBuffer, images[FROM_START], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &value, 1, &range);
        stopWriting(commandBuffer, FROM_START, TRANSFER);
    }

    VkImageMemoryBarrier DepthCopy::getBarrier(DepthCopyPlace place) const
    {
        const VkImageAspectFlags aspects = isStencilFormat(format) ? VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT : VK_IMAGE_ASPECT_DEPTH_BIT;

        VkImageMemoryBarrier barrier = {};
        barrier.sType                = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        barrier.srcQueueFamilyIndex  = VK_QUEUE_FAMILY_IGNORED;
        barrier.dstQueueFamilyIndex  = VK_QUEUE_FAMILY_IGNORED;
        barrier.image                = images[place];
        barrier.subresourceRange     = {aspects, 0, 1, 0, 1};
        return barrier;
    }

    void DepthCopy::startWriting(VkCommandBuffer commandBuffer, DepthCopyPlace place, const Writing& writing) const
    {
        VkImageMemoryBarrier barrier = getBarrier(place);
        barrier.srcAccessMask        = writing.access;
        barrier.dstAccessMask        = writing.access;
        barrier.oldLayout            = VK_IMAGE_LAYOUT_UNDEFINED;
        barrier.newLayout            = writing.layout;

        // The effects of the last frame can still read it
        pLogicalDevice->vkd.CmdPipelineBarrier(commandBuffer,
                                               READING_STAGES | writing.stage,
                                               writing.stage,
                                               0,
                                               0,
                                               nullptr,
                                               0,
                                               nullptr,
                                               1,
                                               &barrier);
    }

    void DepthCopy::stopWriting(VkCommandBuffer commandBuffer, DepthCopyPlace place, const Writing& writing) const
    {
        const bool           isForEffects = place == FROM_START;
        VkImageMemoryBarrier barrier      = getBarrier(place);
        barrier.srcAccessMask             = writing.access;
        barrier.dstAccessMask             = isForEffects ? VK_ACCESS_SHADER_READ_BIT : VK_ACCESS_TRANSFER_READ_BIT;
        barrier.oldLayout                 = writing.layout;
        barrier.newLayout                 = isForEffects ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;

        pLogicalDevice->vkd.CmdPipelineBarrier(commandBuffer,
                                               writing.stage,
                                               READING_STAGES,
                                               0,
                                               0,
                                               nullptr,
                                               0,
                                               nullptr,
                                               1,
                                               &barrier);
    }

    void DepthCopy::copyFrom(VkCommandBuffer commandBuffer, VkImage source, VkImageLayout layout, uint32_t layer, DepthCopyPlace place) const
    {
        VkImageCopy region    = {};
        region.srcSubresource = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, layer, 1};
        region.dstSubresource = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 0, 1};
        region.extent         = {extent.width, extent.height, 1};
        pLogicalDevice->vkd.CmdCopyImage(commandBuffer, source, layout, images[place], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
    }

    // An average of the samples would be a depth between the foreground and the background, so this takes the first one.
    // Every device supports that.
    void DepthCopy::resolveFrom(VkCommandBuffer commandBuffer, const RecordedTarget& source, DepthCopyPlace place) const
    {
        VkRenderingAttachmentInfo depth = {};
        depth.sType                     = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
        depth.imageView                 = source.view;
        depth.imageLayout               = source.finalLayout;
        depth.resolveMode               = VK_RESOLVE_MODE_SAMPLE_ZERO_BIT;
        depth.resolveImageView          = views[place];
        depth.resolveImageLayout        = RESOLVE.layout;
        depth.loadOp                    = VK_ATTACHMENT_LOAD_OP_LOAD;
        depth.storeOp                   = VK_ATTACHMENT_STORE_OP_NONE;

        VkRenderingInfo info  = {};
        info.sType            = VK_STRUCTURE_TYPE_RENDERING_INFO;
        info.renderArea       = {{0, 0}, extent};
        info.layerCount       = 1;
        info.pDepthAttachment = &depth;

        const DeviceDispatch& vkd = pLogicalDevice->vkd;
        (vkd.CmdBeginRendering ? vkd.CmdBeginRendering : vkd.CmdBeginRenderingKHR)(commandBuffer, &info);
        (vkd.CmdEndRendering ? vkd.CmdEndRendering : vkd.CmdEndRenderingKHR)(commandBuffer);
    }
} // namespace vkBasalt
