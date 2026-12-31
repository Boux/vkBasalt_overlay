#include "effect_transfer.hpp"

#include "image.hpp"

namespace vkBasalt
{
    TransferEffect::TransferEffect(LogicalDevice*       pLogicalDevice,
                                   VkFormat             format,
                                   VkExtent2D           imageExtent,
                                   std::vector<VkImage> inputImages,
                                   std::vector<VkImage> outputImages,
                                   Config*              pConfig)
    {
        this->pLogicalDevice = pLogicalDevice;
        this->format         = format;
        this->imageExtent    = imageExtent;
        this->inputImages    = inputImages;
        this->outputImages   = outputImages;
        this->pConfig        = pConfig;
    }

    void TransferEffect::applyEffect(uint32_t imageIndex, VkCommandBuffer commandBuffer)
    {
        copyImage(pLogicalDevice, commandBuffer, inputImages[imageIndex], outputImages[imageIndex], imageExtent, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);
    }

    TransferEffect::~TransferEffect()
    {
    }

} // namespace vkBasalt
