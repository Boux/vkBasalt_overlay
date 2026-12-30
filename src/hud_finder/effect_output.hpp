#ifndef EFFECT_OUTPUT_HPP_INCLUDED
#define EFFECT_OUTPUT_HPP_INCLUDED

#include <array>
#include <memory>
#include <optional>
#include <vector>

#include "command_buffer.hpp"
#include "hud_finder/color_curve_buffer.hpp"
#include "hud_finder/hud_finder.hpp"
#include "logical_device.hpp"
#include "vulkan_include.hpp"

namespace vkBasalt
{
    struct LogicalSwapchain;

    // Puts the HUD back after the effects: with the canvas, or by comparing the image without the HUD with the finished one
    class EffectOutput
    {
    public:
        // The input is what the effects read. The canvas is only used if it's known which way up it is. The curves are null if the
        // colors don't change after the HUD.
        void draw(const LogicalSwapchain&                 swapchain,
                  const FrameWithoutHud&                  frame,
                  uint32_t                                inputIndex,
                  std::optional<bool>                     isFlipped,
                  std::shared_ptr<const ColorCurveBuffer> pCurves,
                  uint32_t                                imageIndex,
                  PresentCommands&                        commands);

        // The GPU has to be done with it
        void destroy(LogicalDevice* pLogicalDevice);

    private:
        static RecordedEffect
             createMask(const LogicalSwapchain& swapchain, const HudCanvas* pCanvas, bool isFlipped, std::shared_ptr<const ColorCurveBuffer> pCurves);
        void destroyCanvasMasks(LogicalDevice* pLogicalDevice);
        void setCopy(LogicalDevice* pLogicalDevice, const std::shared_ptr<const HudCopy>& pNewCopy);

        // Their command buffers are the ones for each swapchain image, for each image in MaskedInput
        RecordedEffect                               compareMask;
        std::array<std::array<RecordedEffect, 2>, 2> canvasMasks;  // Without and with curves, each one upright and flipped
        std::shared_ptr<const HudCopy>               pCopy;        // Its canvas is the one in canvasMasks
    };
} // namespace vkBasalt

#endif // EFFECT_OUTPUT_HPP_INCLUDED
