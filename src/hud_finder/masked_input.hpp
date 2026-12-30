#ifndef MASKED_INPUT_HPP_INCLUDED
#define MASKED_INPUT_HPP_INCLUDED

#include <vector>

#include "hud_finder/image_history.hpp"
#include "logical_device.hpp"
#include "vulkan_include.hpp"

namespace vkBasalt
{
    // The images that the first effect can read with maskHud. The game's own command buffers draw to some of them, so HudCopy
    // can need them for longer than the swapchain.
    class MaskedInput
    {
    public:
        static constexpr uint32_t DRAWN = 0;  // Drawn by EffectInput
        static constexpr uint32_t COUNT = 3;  // The others are copies from BEFORE_HUD and AFTER_COVER
        static constexpr uint32_t getIndex(HudCopyPlace place) { return place + 1; }

        // Throws if there's not enough memory
        MaskedInput(LogicalDevice* pLogicalDevice, const VkSwapchainCreateInfoKHR& swapchainCreateInfo);
        MaskedInput(const MaskedInput&) = delete;
        ~MaskedInput();

        const std::vector<VkImage>& getImages() const { return images; }

        const VkExtent2D extent;
        const VkFormat   format;

    private:
        LogicalDevice*       pLogicalDevice;
        VkDeviceMemory       memory;
        std::vector<VkImage> images;
    };
} // namespace vkBasalt

#endif // MASKED_INPUT_HPP_INCLUDED
