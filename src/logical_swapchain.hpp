#ifndef LOGICAL_SWAPCHAIN_HPP_INCLUDED
#define LOGICAL_SWAPCHAIN_HPP_INCLUDED
#include <vector>
#include <fstream>
#include <string>
#include <iostream>
#include <vector>
#include <memory>

#include "effect_timer.hpp"
#include "effects/effect.hpp"

#include "vulkan_include.hpp"

#include "depth_finder/depth_input.hpp"
#include "game_window.hpp"
#include "hud_finder/effect_input.hpp"
#include "hud_finder/effect_output.hpp"
#include "hud_finder/masked_input.hpp"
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
        std::vector<VkImage>                 fakeImages;  // imageCount images for the game, then INTERMEDIATE_IMAGE_COUNT for the effects
        std::vector<VkCommandBuffer>         commandBuffersEffect;  // imageCount, or with masksHud that many for each image in pMaskedInput
        std::vector<VkCommandBuffer>         commandBuffersNoEffect;
        std::vector<VkSemaphore>             semaphores;
        std::vector<VkSemaphore>             overlaySemaphores;
        std::vector<std::shared_ptr<Effect>> effects;
        std::vector<EffectTime>              effectTimes;  // Of the selected effects, they come first in effects
        EffectTimer                          effectTimer;
        std::shared_ptr<Effect>              defaultTransfer;
        VkDeviceMemory                       fakeImageMemory;
        bool                                 masksHud = false;  // The effects read pMaskedInput and leave the HUD alone
        std::shared_ptr<const MaskedInput>   pMaskedInput;      // Null without masksHud
        bool                                 readsDepth      = false;  // If any of the effects does
        bool                                 isDepthReversed = false;  // What the effects were compiled for
        DepthInput                           depthInput;
        EffectInput                          effectInput;
        EffectOutput                         effectOutput;
        UprightCopy                          noHudView;  // Shows the game without its HUD

        // Effect 0 reads the images the game rendered to, the ones after it take turns with the intermediate images. With the
        // number of effects, it returns the images that the last effect writes to. With masksHud, no effect uses the swapchain,
        // so there's one image for each of pMaskedInput instead of one for each swapchain image.
        std::vector<VkImage> getEffectInputImages(size_t effectIndex) const;

        void destroy();
        void reloadEffects(Config* pConfig);
    };
} // namespace vkBasalt

#endif // LOGICAL_SWAPCHAIN_HPP_INCLUDED
