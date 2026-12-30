#ifndef IMAGE_COMPARISON_HPP_INCLUDED
#define IMAGE_COMPARISON_HPP_INCLUDED

#include <cstdint>
#include <optional>
#include <vector>

#include "effect.hpp"
#include "logical_device.hpp"
#include "vulkan_include.hpp"

namespace vkBasalt
{
    // Reads small versions of a copy and the finished image back from the GPU. It doesn't change any image, it's only an
    // Effect to be recorded like one.
    class ImageComparison : public Effect
    {
    public:
        // The copy has to be in TRANSFER_SRC_OPTIMAL. If it's already small, it has to be RGBA8. Throws if there's not enough memory
        ImageComparison(LogicalDevice*       pLogicalDevice,
                        VkImage              copy,
                        bool                 isCopySmall,
                        std::vector<VkImage> finishedImages,
                        VkExtent2D           imageExtent,
                        VkFormat             swapchainFormat,
                        uint32_t             smallSize,
                        VkFilter             filter);
        ImageComparison(const ImageComparison&) = delete;
        ~ImageComparison() override;

        void applyEffect(uint32_t imageIndex, VkCommandBuffer commandBuffer) override;

        // Returns the fence to submit the commands with, or null while the last ones are still running
        VkFence start();

        // RGBA pixels of the copy and then the finished image. Null if there's nothing new
        std::optional<std::vector<uint8_t>> getPixels();

    private:
        void   createResources(VkFormat swapchainFormat);
        void   destroyResources();
        size_t getImageBytes() const { return smallSize * smallSize * 4; }

        LogicalDevice*       pLogicalDevice;
        VkImage              copy;
        bool                 isCopySmall;
        std::vector<VkImage> finishedImages;
        VkExtent2D           imageExtent;
        uint32_t             smallSize;
        VkFilter             filter;

        VkImage        smallImage   = VK_NULL_HANDLE;  // The copy at the top, the finished image at the bottom
        VkDeviceMemory imageMemory  = VK_NULL_HANDLE;
        VkBuffer       buffer       = VK_NULL_HANDLE;
        VkDeviceMemory bufferMemory = VK_NULL_HANDLE;
        uint8_t*       pPixels      = nullptr;
        VkFence        fence        = VK_NULL_HANDLE;
        bool           isRunning    = false;
    };
} // namespace vkBasalt

#endif // IMAGE_COMPARISON_HPP_INCLUDED
