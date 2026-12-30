#include "hud_finder/masked_input.hpp"

#include "fake_swapchain.hpp"

namespace vkBasalt
{
    MaskedInput::MaskedInput(LogicalDevice* pLogicalDevice, const VkSwapchainCreateInfoKHR& swapchainCreateInfo)
        : extent(swapchainCreateInfo.imageExtent), format(swapchainCreateInfo.imageFormat), pLogicalDevice(pLogicalDevice),
          images(createFakeSwapchainImages(pLogicalDevice, swapchainCreateInfo, COUNT, memory))
    {
    }

    MaskedInput::~MaskedInput()
    {
        for (VkImage image : images)
            pLogicalDevice->vkd.DestroyImage(pLogicalDevice->device, image, nullptr);
        pLogicalDevice->vkd.FreeMemory(pLogicalDevice->device, memory, nullptr);
    }
} // namespace vkBasalt
