#ifndef EFFECT_OUTPUT_HPP_INCLUDED
#define EFFECT_OUTPUT_HPP_INCLUDED

#include <array>
#include <memory>
#include <optional>
#include <vector>

#include "effect.hpp"
#include "hud_finder/hud_finder.hpp"
#include "logical_device.hpp"
#include "vulkan_include.hpp"

namespace vkBasalt
{
    struct LogicalSwapchain;
    struct PresentCommands;

    // Puts the HUD back after the effects: with the canvas, or by comparing the image without the HUD with the finished one
    class EffectOutput
    {
    public:
        // The canvas is only used if it's known which way up it is
        void draw(const LogicalSwapchain& swapchain,
                  const FrameWithoutHud&  frame,
                  std::optional<bool>     isFlipped,
                  uint32_t                imageIndex,
                  PresentCommands&        commands);

        // The GPU has to be done with it
        void destroy(LogicalDevice* pLogicalDevice);

    private:
        struct Mask
        {
            std::shared_ptr<Effect>      pEffect;
            std::vector<VkCommandBuffer> commandBuffers;  // One for each swapchain image
        };

        static Mask createMask(const LogicalSwapchain& swapchain, const HudCanvas* pCanvas, bool isFlipped);
        static void destroyMask(LogicalDevice* pLogicalDevice, Mask& mask);
        void        setCopy(LogicalDevice* pLogicalDevice, const std::shared_ptr<const HudCopy>& pNewCopy);

        Mask                           compareMask;
        std::array<Mask, 2>            canvasMasks;  // Upright, flipped
        std::shared_ptr<const HudCopy> pCopy;        // Its canvas is the one in canvasMasks
    };
} // namespace vkBasalt

#endif // EFFECT_OUTPUT_HPP_INCLUDED
