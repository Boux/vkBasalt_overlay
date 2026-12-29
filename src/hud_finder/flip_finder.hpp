#ifndef FLIP_FINDER_HPP_INCLUDED
#define FLIP_FINDER_HPP_INCLUDED

#include <optional>
#include <vector>

#include "effect.hpp"
#include "logical_device.hpp"
#include "vulkan_include.hpp"

namespace vkBasalt
{
    // Unity games can draw upside down and only turn the image around after the HUD. This compares small versions of the
    // copy without the HUD and the finished image to find out. It doesn't change any image, it's only an Effect to be recorded like one.
    class FlipFinder : public Effect
    {
    public:
        // The copy has to be in TRANSFER_SRC_OPTIMAL. Throws if there's not enough memory
        FlipFinder(LogicalDevice*       pLogicalDevice,
                   VkImage              copy,
                   std::vector<VkImage> finishedImages,
                   VkExtent2D           imageExtent,
                   VkFormat             swapchainFormat);
        FlipFinder(const FlipFinder&) = delete;
        ~FlipFinder() override;

        void applyEffect(uint32_t imageIndex, VkCommandBuffer commandBuffer) override;

        // Returns the fence to submit the commands with, or null while the last ones are still running
        VkFence start();

        struct Result
        {
            bool  isFlipped;  // The last answer if the new one isn't clear
            float hudShare;   // How much of the screen changed after the copy, from 0 to 1
        };

        // Null if there's nothing new
        std::optional<Result> getResult(std::optional<bool> lastAnswer);

    private:
        void createResources(VkFormat swapchainFormat);
        void destroyResources();

        LogicalDevice*       pLogicalDevice;
        VkImage              copy;
        std::vector<VkImage> finishedImages;
        VkExtent2D           imageExtent;

        VkImage        smallImage  = VK_NULL_HANDLE;  // The copy at the top, the finished image at the bottom
        VkDeviceMemory imageMemory = VK_NULL_HANDLE;
        VkBuffer       buffer       = VK_NULL_HANDLE;
        VkDeviceMemory bufferMemory = VK_NULL_HANDLE;
        void*          pPixels      = nullptr;
        VkFence        fence        = VK_NULL_HANDLE;
        bool           isRunning    = false;
    };
} // namespace vkBasalt

#endif // FLIP_FINDER_HPP_INCLUDED
