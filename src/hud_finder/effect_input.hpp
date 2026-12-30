#ifndef EFFECT_INPUT_HPP_INCLUDED
#define EFFECT_INPUT_HPP_INCLUDED

#include <memory>
#include <optional>
#include <vector>

#include "hud_finder/color_correction.hpp"
#include "hud_finder/upright_copy.hpp"
#include "logical_device.hpp"
#include "vulkan_include.hpp"

namespace vkBasalt
{
    // Chooses the image that the effects read. That's the copy without the HUD if it's in MaskedInput and doesn't need any changes.
    // Otherwise this draws the game without its HUD, or the finished image if there's no copy.
    class EffectInput
    {
    public:
        // Returns the index of the image in MaskedInput
        uint32_t draw(const LogicalSwapchain& swapchain, const FrameWithoutHud& frame, uint32_t imageIndex, PresentCommands& commands);

        // If the copy without the HUD is upside down. Empty if it's not known yet
        std::optional<bool> getFlip() const { return uprightCopy.getFlip(); }

        // What the game did to the colors after the HUD of the last drawn frame. Null if the frame was drawn without that
        std::shared_ptr<const ColorCurveBuffer> getColorCurves() const { return pUsedCurves; }

        // The GPU has to be done with it
        void destroy(LogicalDevice* pLogicalDevice);

    private:
        bool canReadCopy(const LogicalSwapchain& swapchain, const FrameWithoutHud& frame) const;
        void drawFinishedImage(const LogicalSwapchain& swapchain, const std::vector<VkImage>& targets, uint32_t imageIndex, PresentCommands& commands);

        UprightCopy                             uprightCopy;
        ColorCorrection                         colorCorrection;
        std::shared_ptr<const ColorCurveBuffer> pUsedCurves;
        std::vector<VkCommandBuffer>            finishedImageCommands;  // One for each swapchain image
        std::vector<VkCommandBuffer>            copyCommands;           // One for each image in MaskedInput
    };
} // namespace vkBasalt

#endif // EFFECT_INPUT_HPP_INCLUDED
