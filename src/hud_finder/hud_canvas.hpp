#ifndef HUD_CANVAS_HPP_INCLUDED
#define HUD_CANVAS_HPP_INCLUDED

#include <vector>

#include "logical_device.hpp"
#include "vulkan_include.hpp"

namespace vkBasalt
{
    // Images of our own that the HUD is drawn on again. The first one starts black and the second one grey, so how
    // different they are in the end tells how see-through the HUD is.
    class HudCanvas
    {
    public:
        static constexpr uint32_t IMAGE_COUNT = 2;

        // Throws if there's not enough memory
        HudCanvas(LogicalDevice* pLogicalDevice, VkExtent2D extent, VkFormat format);
        HudCanvas(const HudCanvas&) = delete;
        ~HudCanvas();

        // Outside of a pass. The images are in COLOR_ATTACHMENT_OPTIMAL after this
        void clear(VkCommandBuffer commandBuffer) const;

        VkImage     getImage(uint32_t index) const { return images[index]; }
        VkImageView getView(uint32_t index) const { return views[index]; }

        const VkFormat format;  // The one that the game's pipelines draw the HUD with

    private:
        LogicalDevice*           pLogicalDevice;
        VkDeviceMemory           memory = VK_NULL_HANDLE;
        std::vector<VkImage>     images;
        std::vector<VkImageView> views;
    };

    // Draws that count something in the stencil image can't be done again, because they would count it twice
    bool canDrawAgain(VkStencilOp failOp, VkStencilOp passOp, VkStencilOp depthFailOp, VkCompareOp compareOp);
} // namespace vkBasalt

#endif // HUD_CANVAS_HPP_INCLUDED
