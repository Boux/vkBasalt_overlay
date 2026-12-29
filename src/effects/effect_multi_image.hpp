#ifndef EFFECT_MULTI_IMAGE_HPP_INCLUDED
#define EFFECT_MULTI_IMAGE_HPP_INCLUDED

#include <memory>
#include <vector>

#include "vulkan_include.hpp"

#include "effect_simple.hpp"
#include "hud_finder/color_curve_buffer.hpp"
#include "logical_device.hpp"

namespace vkBasalt
{
    // A SimpleEffect that reads more than one image. The first one is in set 0, the others are in set 1.
    class MultiImageEffect : public SimpleEffect
    {
    public:
        ~MultiImageEffect() override;
        void applyEffect(uint32_t imageIndex, VkCommandBuffer commandBuffer) override;

    protected:
        struct MoreImages
        {
            std::vector<VkImage> images;  // One for each swapchain image, they can all be the same
            VkFormat             format;
            VkImageLayout        layout;  // Before and after the effect
        };

        // The curves are in set 2, and can be null
        void init(LogicalDevice*                          pLogicalDevice,
                  VkFormat                                format,
                  VkExtent2D                              imageExtent,
                  std::vector<VkImage>                    inputImages,
                  std::vector<VkImage>                    outputImages,
                  std::vector<MoreImages>                 newMoreImages,
                  std::shared_ptr<const ColorCurveBuffer> pNewCurves);

    private:
        std::vector<VkImageMemoryBarrier> getBarriers(uint32_t imageIndex) const;

        std::vector<MoreImages>                 moreImages;
        std::vector<std::vector<VkImageView>>   moreViews;
        VkDescriptorSetLayout                   moreDescriptorSetLayout = VK_NULL_HANDLE;
        VkDescriptorPool                        moreDescriptorPool      = VK_NULL_HANDLE;
        std::vector<VkDescriptorSet>            moreDescriptorSets;
        std::shared_ptr<const ColorCurveBuffer> pCurves;
    };
} // namespace vkBasalt

#endif // EFFECT_MULTI_IMAGE_HPP_INCLUDED
