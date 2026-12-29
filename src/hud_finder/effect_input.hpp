#ifndef EFFECT_INPUT_HPP_INCLUDED
#define EFFECT_INPUT_HPP_INCLUDED

#include <vector>

#include "hud_finder/upright_copy.hpp"
#include "logical_device.hpp"
#include "vulkan_include.hpp"

namespace vkBasalt
{
    // Fills the image that the effects read: with the game without its HUD, or with the finished image if there's no copy
    class EffectInput
    {
    public:
        void draw(const LogicalSwapchain& swapchain, const FrameWithoutHud& frame, uint32_t imageIndex, PresentCommands& commands);

        // If the copy without the HUD is upside down. Empty if it's not known yet
        std::optional<bool> getFlip() const { return uprightCopy.getFlip(); }

        // The GPU has to be done with it
        void destroy(LogicalDevice* pLogicalDevice);

    private:
        UprightCopy                  uprightCopy;
        std::vector<VkCommandBuffer> finishedImageCommands;  // One for each swapchain image
    };
} // namespace vkBasalt

#endif // EFFECT_INPUT_HPP_INCLUDED
