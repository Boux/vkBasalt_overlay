#ifndef NO_HUD_VIEW_HPP_INCLUDED
#define NO_HUD_VIEW_HPP_INCLUDED

#include <array>
#include <memory>
#include <optional>
#include <vector>

#include "hud_finder/flip_finder.hpp"
#include "hud_finder/hud_finder.hpp"
#include "logical_device.hpp"
#include "vulkan_include.hpp"

namespace vkBasalt
{
    struct LogicalSwapchain;

    // What vkBasalt submits when the game presents
    struct PresentCommands
    {
        std::vector<VkCommandBuffer> commandBuffers;
        VkFence                      fence = VK_NULL_HANDLE;
    };

    // Shows the game without its HUD
    class NoHudView
    {
    public:
        // Replaces the commands that draw the normal frame, once it's known which way up the copy is
        void show(const LogicalSwapchain& swapchain, const FrameWithoutHud& frame, uint32_t imageIndex, PresentCommands& commands);

        // The GPU has to be done with it
        void destroy(LogicalDevice* pLogicalDevice);

    private:
        // The command buffers are one for each swapchain image
        struct Place
        {
            std::shared_ptr<FlipFinder>                 pFlipFinder;
            std::vector<VkCommandBuffer>                flipCommands;
            std::array<std::vector<VkCommandBuffer>, 2> viewCommands;  // Upright, flipped
        };

        Place createPlace(const LogicalSwapchain& swapchain, HudCopyPlace place) const;
        void  updateFlip(FlipFinder& flipFinder);

        std::shared_ptr<const HudCopy>                         pCopy;
        std::array<std::optional<Place>, HUD_COPY_PLACE_COUNT> places;
        std::optional<bool>                                    isFlipped;
    };
} // namespace vkBasalt

#endif // NO_HUD_VIEW_HPP_INCLUDED
