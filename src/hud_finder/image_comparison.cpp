#include "hud_finder/image_comparison.hpp"

#include <iterator>

#include "buffer.hpp"
#include "format.hpp"
#include "image.hpp"

namespace vkBasalt
{
    namespace
    {
        VkImageMemoryBarrier getBarrier(VkImage image, VkAccessFlags srcAccess, VkAccessFlags dstAccess, VkImageLayout oldLayout, VkImageLayout newLayout)
        {
            VkImageMemoryBarrier barrier = {};
            barrier.sType                = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
            barrier.srcAccessMask        = srcAccess;
            barrier.dstAccessMask        = dstAccess;
            barrier.oldLayout            = oldLayout;
            barrier.newLayout            = newLayout;
            barrier.srcQueueFamilyIndex  = VK_QUEUE_FAMILY_IGNORED;
            barrier.dstQueueFamilyIndex  = VK_QUEUE_FAMILY_IGNORED;
            barrier.image                = image;
            barrier.subresourceRange     = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
            return barrier;
        }
    } // namespace

    ImageComparison::ImageComparison(LogicalDevice*       pLogicalDevice,
                                     VkImage              copy,
                                     bool                 isCopySmall,
                                     std::vector<VkImage> finishedImages,
                                     VkExtent2D           imageExtent,
                                     VkFormat             swapchainFormat,
                                     uint32_t             smallSize,
                                     VkFilter             filter)
        : pLogicalDevice(pLogicalDevice), copy(copy), isCopySmall(isCopySmall), finishedImages(std::move(finishedImages)), imageExtent(imageExtent),
          smallSize(smallSize), filter(filter)
    {
        try
        {
            createResources(swapchainFormat);
        }
        catch (...)
        {
            destroyResources();
            throw;
        }
    }

    ImageComparison::~ImageComparison()
    {
        destroyResources();
    }

    void ImageComparison::createResources(VkFormat swapchainFormat)
    {
        // Blits convert the colors between sRGB and UNORM, so this has to be the same kind as the other images
        smallImage = createImages(pLogicalDevice,
                                  1,
                                  {smallSize, smallSize * 2, 1},
                                  isSRGB(swapchainFormat) ? VK_FORMAT_R8G8B8A8_SRGB : VK_FORMAT_R8G8B8A8_UNORM,
                                  VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
                                  VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
                                  imageMemory)
                         .front();

        createBuffer(pLogicalDevice,
                     getImageBytes() * 2,
                     VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                     VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                     buffer,
                     bufferMemory);
        throwIfFailed(pLogicalDevice->vkd.MapMemory(pLogicalDevice->device, bufferMemory, 0, VK_WHOLE_SIZE, 0, (void**) &pPixels), "map buffer memory");

        VkFenceCreateInfo fenceInfo = {};
        fenceInfo.sType             = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        throwIfFailed(pLogicalDevice->vkd.CreateFence(pLogicalDevice->device, &fenceInfo, nullptr, &fence), "create a fence");
    }

    void ImageComparison::destroyResources()
    {
        pLogicalDevice->vkd.DestroyFence(pLogicalDevice->device, fence, nullptr);
        pLogicalDevice->vkd.DestroyBuffer(pLogicalDevice->device, buffer, nullptr);
        pLogicalDevice->vkd.FreeMemory(pLogicalDevice->device, bufferMemory, nullptr);
        pLogicalDevice->vkd.DestroyImage(pLogicalDevice->device, smallImage, nullptr);
        pLogicalDevice->vkd.FreeMemory(pLogicalDevice->device, imageMemory, nullptr);
    }

    void ImageComparison::applyEffect(uint32_t imageIndex, VkCommandBuffer commandBuffer)
    {
        constexpr VkImageLayout SRC_LAYOUT = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        constexpr VkImageLayout DST_LAYOUT = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;

        const VkImage              finishedImage = finishedImages[imageIndex];
        const VkImageMemoryBarrier before[]      = {
            getBarrier(finishedImage, VK_ACCESS_MEMORY_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, SRC_LAYOUT),
            getBarrier(smallImage, 0, VK_ACCESS_TRANSFER_WRITE_BIT, VK_IMAGE_LAYOUT_UNDEFINED, DST_LAYOUT)};
        pLogicalDevice->vkd.CmdPipelineBarrier(commandBuffer,
                                               VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                                               VK_PIPELINE_STAGE_TRANSFER_BIT,
                                               0,
                                               0,
                                               nullptr,
                                               0,
                                               nullptr,
                                               std::size(before),
                                               before);

        const VkImageSubresourceLayers layers = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        const int32_t                  size   = smallSize;
        const VkOffset3D               end    = {(int32_t) imageExtent.width, (int32_t) imageExtent.height, 1};
        const VkImageCopy              small  = {layers, {}, layers, {}, {smallSize, smallSize, 1}};
        const VkImageBlit              top    = {layers, {{}, end}, layers, {{}, {size, size, 1}}};
        const VkImageBlit              bottom = {layers, {{}, end}, layers, {{0, size, 0}, {size, size * 2, 1}}};
        if (isCopySmall)
            pLogicalDevice->vkd.CmdCopyImage(commandBuffer, copy, SRC_LAYOUT, smallImage, DST_LAYOUT, 1, &small);
        else
            pLogicalDevice->vkd.CmdBlitImage(commandBuffer, copy, SRC_LAYOUT, smallImage, DST_LAYOUT, 1, &top, filter);
        pLogicalDevice->vkd.CmdBlitImage(commandBuffer, finishedImage, SRC_LAYOUT, smallImage, DST_LAYOUT, 1, &bottom, filter);

        const VkImageMemoryBarrier after[] = {
            getBarrier(finishedImage, VK_ACCESS_TRANSFER_READ_BIT, VK_ACCESS_MEMORY_READ_BIT, SRC_LAYOUT, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR),
            getBarrier(smallImage, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT, DST_LAYOUT, SRC_LAYOUT)};
        pLogicalDevice->vkd.CmdPipelineBarrier(commandBuffer,
                                               VK_PIPELINE_STAGE_TRANSFER_BIT,
                                               VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                                               0,
                                               0,
                                               nullptr,
                                               0,
                                               nullptr,
                                               std::size(after),
                                               after);

        VkBufferImageCopy region = {};
        region.imageSubresource  = layers;
        region.imageExtent       = {smallSize, smallSize * 2, 1};
        pLogicalDevice->vkd.CmdCopyImageToBuffer(commandBuffer, smallImage, SRC_LAYOUT, buffer, 1, &region);

        VkMemoryBarrier hostBarrier = {};
        hostBarrier.sType           = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
        hostBarrier.srcAccessMask   = VK_ACCESS_TRANSFER_WRITE_BIT;
        hostBarrier.dstAccessMask   = VK_ACCESS_HOST_READ_BIT;
        pLogicalDevice->vkd.CmdPipelineBarrier(
            commandBuffer, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &hostBarrier, 0, nullptr, 0, nullptr);
    }

    VkFence ImageComparison::start()
    {
        if (isRunning || pLogicalDevice->vkd.ResetFences(pLogicalDevice->device, 1, &fence) != VK_SUCCESS)
            return VK_NULL_HANDLE;

        isRunning = true;
        return fence;
    }

    std::optional<std::vector<uint8_t>> ImageComparison::getPixels()
    {
        if (!isRunning || pLogicalDevice->vkd.WaitForFences(pLogicalDevice->device, 1, &fence, VK_TRUE, 0) != VK_SUCCESS)
            return std::nullopt;

        isRunning = false;
        return std::vector<uint8_t>(pPixels, pPixels + getImageBytes() * 2);
    }
} // namespace vkBasalt
