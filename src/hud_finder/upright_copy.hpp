#ifndef UPRIGHT_COPY_HPP_INCLUDED
#define UPRIGHT_COPY_HPP_INCLUDED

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
    struct PresentCommands;

    // Draws the copy without the HUD to other images, the right way up
    class UprightCopy
    {
    public:
        // The targets are one for each swapchain image, and always the same. Returns false if it's not known yet
        // which way up the copy is. The commands that find out are added in both cases.
        bool draw(const LogicalSwapchain&     swapchain,
                  const std::vector<VkImage>& targets,
                  const FrameWithoutHud&      frame,
                  uint32_t                    imageIndex,
                  PresentCommands&            commands);

        // Empty if it's not known yet
        std::optional<bool> getFlip() const { return isFlipped; }

        // The GPU has to be done with it
        void destroy(LogicalDevice* pLogicalDevice);

    private:
        // The command buffers are one for each swapchain image
        struct Place
        {
            std::shared_ptr<FlipFinder>                 pFlipFinder;
            std::vector<VkCommandBuffer>                flipCommands;
            std::array<std::vector<VkCommandBuffer>, 2> drawCommands;  // Upright, flipped
        };

        Place createPlace(const LogicalSwapchain& swapchain, const std::vector<VkImage>& targets, HudCopyPlace place) const;
        void  updateFlip(LogicalDevice* pLogicalDevice, FlipFinder& flipFinder);

        std::shared_ptr<const HudCopy>                         pCopy;
        std::array<std::optional<Place>, HUD_COPY_PLACE_COUNT> places;
        std::optional<bool>                                    isFlipped;
    };
} // namespace vkBasalt

#endif // UPRIGHT_COPY_HPP_INCLUDED
