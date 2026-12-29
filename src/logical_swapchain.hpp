#ifndef LOGICAL_SWAPCHAIN_HPP_INCLUDED
#define LOGICAL_SWAPCHAIN_HPP_INCLUDED
#include <vector>
#include <fstream>
#include <string>
#include <iostream>
#include <vector>
#include <memory>

#include "effects/effect.hpp"

#include "vulkan_include.hpp"

#include "game_window.hpp"
#include "hud_finder/effect_input.hpp"
#include "hud_finder/upright_copy.hpp"
#include "logical_device.hpp"

namespace vkBasalt
{
    class Config;

    // for each swapchain, we have the Images and the other stuff we need to execute the compute shader
    struct LogicalSwapchain
    {
        LogicalDevice*                       pLogicalDevice;
        VkSwapchainCreateInfoKHR             swapchainCreateInfo;
        std::vector<uint32_t>                queueFamilyIndices;  // swapchainCreateInfo points to this
        VkExtent2D                           imageExtent;
        VkFormat                             format;
        GameWindow                           window;
        uint32_t                             imageCount;
        std::vector<VkImage>                 images;
        std::vector<VkImageView>             imageViews;  // for overlay rendering
        std::vector<VkImage>                 fakeImages;  // imageCount images for the game, then INTERMEDIATE_IMAGE_COUNT for the effects,
                                                          // then the masked input image if the HUD finder is on
        std::vector<VkCommandBuffer>         commandBuffersEffect;
        std::vector<VkCommandBuffer>         commandBuffersNoEffect;
        std::vector<VkSemaphore>             semaphores;
        std::vector<VkSemaphore>             overlaySemaphores;
        std::vector<std::shared_ptr<Effect>> effects;
        std::shared_ptr<Effect>              defaultTransfer;
        VkDeviceMemory                       fakeImageMemory;
        bool                                 masksHud = false;  // The effects read the masked input image and leave the HUD alone
        EffectInput                          effectInput;
        UprightCopy                          noHudView;  // Shows the game without its HUD

        VkImage getMaskedInputImage() const { return fakeImages.back(); }

        void destroy();
        void reloadEffects(Config* pConfig);
    };
} // namespace vkBasalt

#endif // LOGICAL_SWAPCHAIN_HPP_INCLUDED
