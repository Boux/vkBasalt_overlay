#ifndef COLOR_CORRECTION_HPP_INCLUDED
#define COLOR_CORRECTION_HPP_INCLUDED

#include <array>
#include <memory>
#include <vector>

#include "command_buffer.hpp"
#include "hud_finder/color_change.hpp"
#include "hud_finder/color_curve_buffer.hpp"
#include "hud_finder/hud_finder.hpp"
#include "hud_finder/image_comparison.hpp"
#include "logical_device.hpp"
#include "vulkan_include.hpp"

namespace vkBasalt
{
    struct LogicalSwapchain;

    // For games that change the colors of the whole image after the HUD: gives the image without the HUD the same colors as the
    // finished one
    class ColorCorrection
    {
    public:
        // The targets are one for each swapchain image, and always the same. Returns null if it didn't draw anything, because
        // the colors don't change or it's not known how. The commands that find out are added in both cases.
        std::shared_ptr<const ColorCurveBuffer> draw(const LogicalSwapchain&     swapchain,
                                                     const std::vector<VkImage>& targets,
                                                     const FrameWithoutHud&      frame,
                                                     bool                        isFlipped,
                                                     uint32_t                    imageIndex,
                                                     PresentCommands&            commands);

        // Null if the colors don't change
        const ColorCurve* getCurve() const { return change.getCurve(); }

        // The GPU has to be done with it
        void destroy(LogicalDevice* pLogicalDevice);

    private:
        void setCopy(const LogicalSwapchain& swapchain, const std::shared_ptr<const HudCopy>& pNewCopy);
        void destroyEffects(LogicalDevice* pLogicalDevice);
        void compare(LogicalDevice* pLogicalDevice, bool isFlipped, uint32_t imageIndex, PresentCommands& commands);

        ColorChange                       change;
        std::shared_ptr<ColorCurveBuffer> pCurves;

        std::shared_ptr<const HudCopy>                                  pCopy;
        std::shared_ptr<ImageComparison>                                pComparison;  // Null if there wasn't enough memory
        std::vector<VkCommandBuffer>                                    comparisonCommands;
        std::array<std::array<RecordedEffect, 2>, HUD_COPY_PLACE_COUNT> effects;  // For each place, upright and flipped
    };
} // namespace vkBasalt

#endif // COLOR_CORRECTION_HPP_INCLUDED
