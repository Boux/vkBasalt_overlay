#ifndef EFFECT_HUD_MASK_HPP_INCLUDED
#define EFFECT_HUD_MASK_HPP_INCLUDED

#include <vector>

#include "vulkan_include.hpp"

#include "effect_simple.hpp"
#include "hud_finder/hud_canvas.hpp"
#include "logical_device.hpp"

namespace vkBasalt
{
    // Runs after the other effects and puts the HUD of the finished image back. With a canvas, the effects also stay visible
    // behind see-through parts of the HUD.
    class HudMaskEffect : public SimpleEffect
    {
    public:
        HudMaskEffect(LogicalDevice*       pLogicalDevice,
                      VkFormat             format,
                      VkExtent2D           imageExtent,
                      std::vector<VkImage> imagesWithEffects,
                      std::vector<VkImage> imagesWithoutHud,
                      std::vector<VkImage> finishedImages,
                      std::vector<VkImage> outputImages,
                      const HudCanvas*     pCanvas,
                      bool                 isCanvasFlipped);
        ~HudMaskEffect() override;
        void applyEffect(uint32_t imageIndex, VkCommandBuffer commandBuffer) override;

    private:
        std::vector<VkImageMemoryBarrier> getBarriers(uint32_t imageIndex) const;

        const HudCanvas*             pCanvas;  // Can be null
        std::vector<VkImage>         imagesWithoutHud;
        std::vector<VkImage>         finishedImages;
        std::vector<VkImageView>     viewsWithoutHud;
        std::vector<VkImageView>     finishedViews;
        VkDescriptorSetLayout        maskDescriptorSetLayout = VK_NULL_HANDLE;
        VkDescriptorPool             maskDescriptorPool      = VK_NULL_HANDLE;
        std::vector<VkDescriptorSet> maskDescriptorSets;
    };
} // namespace vkBasalt

#endif // EFFECT_HUD_MASK_HPP_INCLUDED
