#ifndef EFFECT_BLIT_HPP_INCLUDED
#define EFFECT_BLIT_HPP_INCLUDED

#include <vector>

#include "vulkan_include.hpp"

#include "effect.hpp"
#include "logical_device.hpp"

namespace vkBasalt
{
    // Like TransferEffect, but the images can have different formats and there's only one input image
    class BlitEffect : public Effect
    {
    public:
        // The input image has to be in TRANSFER_SRC_OPTIMAL
        BlitEffect(LogicalDevice* pLogicalDevice, VkImage inputImage, VkExtent2D imageExtent, std::vector<VkImage> outputImages, bool isFlipped);
        void applyEffect(uint32_t imageIndex, VkCommandBuffer commandBuffer) override;

    private:
        LogicalDevice*       pLogicalDevice;
        VkImage              inputImage;
        VkExtent2D           imageExtent;
        std::vector<VkImage> outputImages;
        bool                 isFlipped;  // Turns the image upside down
    };
} // namespace vkBasalt

#endif // EFFECT_BLIT_HPP_INCLUDED
