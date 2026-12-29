#include "hud_finder/flip_finder.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <iterator>
#include <numeric>

#include "buffer.hpp"
#include "format.hpp"
#include "image.hpp"

namespace vkBasalt
{
    namespace
    {
        constexpr uint32_t SMALL_SIZE  = 32;
        constexpr size_t   PIXEL_COUNT = SMALL_SIZE * SMALL_SIZE;
        constexpr size_t   IMAGE_BYTES = PIXEL_COUNT * 4;

        constexpr int SAME_COLOR = 2;  // Like in hud_mask.frag.glsl

        constexpr float MIN_SIMILARITY = 0.5f;  // Below this, a menu can cover the whole game
        constexpr float MIN_DIFFERENCE = 0.1f;

        using SmallImage = std::array<float, PIXEL_COUNT>;

        // Without the average brightness and the contrast, because games can also change those after the HUD
        SmallImage readShapes(const uint8_t* pPixels)
        {
            SmallImage image;
            for (size_t i = 0; i < PIXEL_COUNT; i++)
                image[i] = pPixels[i * 4] + pPixels[i * 4 + 1] + pPixels[i * 4 + 2];

            const float average = std::accumulate(image.begin(), image.end(), 0.0f) / PIXEL_COUNT;
            for (float& pixel : image)
                pixel -= average;

            const float contrast = std::sqrt(std::inner_product(image.begin(), image.end(), image.begin(), 0.0f));
            for (float& pixel : image)
                pixel /= std::max(contrast, 1.0f);
            return image;
        }

        size_t getFlippedIndex(size_t i)
        {
            return (SMALL_SIZE - 1 - i / SMALL_SIZE) * SMALL_SIZE + i % SMALL_SIZE;
        }

        SmallImage flip(const SmallImage& image)
        {
            SmallImage flipped;
            for (size_t i = 0; i < PIXEL_COUNT; i++)
                flipped[i] = image[getFlippedIndex(i)];
            return flipped;
        }

        bool isSamePixel(const uint8_t* pA, const uint8_t* pB)
        {
            return std::equal(pA, pA + 3, pB, [](uint8_t a, uint8_t b) { return std::abs(a - b) <= SAME_COLOR; });
        }

        float getHudShare(const uint8_t* pCopyPixels, const uint8_t* pFinishedPixels, bool isFlipped)
        {
            size_t hudPixels = 0;
            for (size_t i = 0; i < PIXEL_COUNT; i++)
                hudPixels += !isSamePixel(pCopyPixels + (isFlipped ? getFlippedIndex(i) : i) * 4, pFinishedPixels + i * 4);
            return (float) hudPixels / PIXEL_COUNT;
        }

        // 1 if they have the same shapes, around 0 if they have nothing in common
        float getSimilarity(const SmallImage& a, const SmallImage& b)
        {
            return std::inner_product(a.begin(), a.end(), b.begin(), 0.0f);
        }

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

    FlipFinder::FlipFinder(
        LogicalDevice* pLogicalDevice, VkImage copy, std::vector<VkImage> finishedImages, VkExtent2D imageExtent, VkFormat swapchainFormat)
        : pLogicalDevice(pLogicalDevice), copy(copy), finishedImages(std::move(finishedImages)), imageExtent(imageExtent)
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

    FlipFinder::~FlipFinder()
    {
        destroyResources();
    }

    void FlipFinder::createResources(VkFormat swapchainFormat)
    {
        // Blits convert the colors between sRGB and UNORM, so this has to be the same kind as the other images
        smallImage = createImages(pLogicalDevice,
                                  1,
                                  {SMALL_SIZE, SMALL_SIZE * 2, 1},
                                  isSRGB(swapchainFormat) ? VK_FORMAT_R8G8B8A8_SRGB : VK_FORMAT_R8G8B8A8_UNORM,
                                  VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
                                  VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
                                  imageMemory)
                         .front();

        createBuffer(pLogicalDevice,
                     IMAGE_BYTES * 2,
                     VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                     VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                     buffer,
                     bufferMemory);
        throwIfFailed(pLogicalDevice->vkd.MapMemory(pLogicalDevice->device, bufferMemory, 0, VK_WHOLE_SIZE, 0, &pPixels), "map buffer memory");

        VkFenceCreateInfo fenceInfo = {};
        fenceInfo.sType             = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        throwIfFailed(pLogicalDevice->vkd.CreateFence(pLogicalDevice->device, &fenceInfo, nullptr, &fence), "create a fence");
    }

    void FlipFinder::destroyResources()
    {
        pLogicalDevice->vkd.DestroyFence(pLogicalDevice->device, fence, nullptr);
        pLogicalDevice->vkd.DestroyBuffer(pLogicalDevice->device, buffer, nullptr);
        pLogicalDevice->vkd.FreeMemory(pLogicalDevice->device, bufferMemory, nullptr);
        pLogicalDevice->vkd.DestroyImage(pLogicalDevice->device, smallImage, nullptr);
        pLogicalDevice->vkd.FreeMemory(pLogicalDevice->device, imageMemory, nullptr);
    }

    void FlipFinder::applyEffect(uint32_t imageIndex, VkCommandBuffer commandBuffer)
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
        const int32_t                  size   = SMALL_SIZE;
        const VkOffset3D               end    = {(int32_t) imageExtent.width, (int32_t) imageExtent.height, 1};
        const VkImageBlit              top    = {layers, {{}, end}, layers, {{}, {size, size, 1}}};
        const VkImageBlit              bottom = {layers, {{}, end}, layers, {{0, size, 0}, {size, size * 2, 1}}};
        pLogicalDevice->vkd.CmdBlitImage(commandBuffer, copy, SRC_LAYOUT, smallImage, DST_LAYOUT, 1, &top, VK_FILTER_LINEAR);
        pLogicalDevice->vkd.CmdBlitImage(commandBuffer, finishedImage, SRC_LAYOUT, smallImage, DST_LAYOUT, 1, &bottom, VK_FILTER_LINEAR);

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
        region.imageExtent       = {SMALL_SIZE, SMALL_SIZE * 2, 1};
        pLogicalDevice->vkd.CmdCopyImageToBuffer(commandBuffer, smallImage, SRC_LAYOUT, buffer, 1, &region);

        VkMemoryBarrier hostBarrier = {};
        hostBarrier.sType           = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
        hostBarrier.srcAccessMask   = VK_ACCESS_TRANSFER_WRITE_BIT;
        hostBarrier.dstAccessMask   = VK_ACCESS_HOST_READ_BIT;
        pLogicalDevice->vkd.CmdPipelineBarrier(
            commandBuffer, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &hostBarrier, 0, nullptr, 0, nullptr);
    }

    VkFence FlipFinder::start()
    {
        if (isRunning || pLogicalDevice->vkd.ResetFences(pLogicalDevice->device, 1, &fence) != VK_SUCCESS)
            return VK_NULL_HANDLE;

        isRunning = true;
        return fence;
    }

    std::optional<FlipFinder::Result> FlipFinder::getResult(std::optional<bool> lastAnswer)
    {
        if (!isRunning || pLogicalDevice->vkd.WaitForFences(pLogicalDevice->device, 1, &fence, VK_TRUE, 0) != VK_SUCCESS)
            return std::nullopt;

        isRunning = false;
        std::array<uint8_t, IMAGE_BYTES * 2> pixels;
        std::memcpy(pixels.data(), pPixels, pixels.size());
        const uint8_t* pCopyPixels     = pixels.data();
        const uint8_t* pFinishedPixels = pixels.data() + IMAGE_BYTES;

        const SmallImage copyShapes     = readShapes(pCopyPixels);
        const SmallImage finishedShapes = readShapes(pFinishedPixels);
        const float      upright        = getSimilarity(copyShapes, finishedShapes);
        const float      flipped        = getSimilarity(copyShapes, flip(finishedShapes));
        const bool       isClear        = std::max(upright, flipped) > MIN_SIMILARITY && std::abs(upright - flipped) > MIN_DIFFERENCE;
        const bool       isFlipped      = lastAnswer && !isClear ? *lastAnswer : flipped > upright;
        return Result{isFlipped, getHudShare(pCopyPixels, pFinishedPixels, isFlipped)};
    }
} // namespace vkBasalt
