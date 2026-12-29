#ifndef EFFECT_HUD_INPUT_HPP_INCLUDED
#define EFFECT_HUD_INPUT_HPP_INCLUDED

#include <memory>
#include <vector>

#include "vulkan_include.hpp"

#include "effect_multi_image.hpp"
#include "hud_finder/hud_copy.hpp"
#include "logical_device.hpp"

namespace vkBasalt
{
    // Makes the image without the HUD for games that change the colors after the HUD: it gets the colors of the finished image
    class HudInputEffect : public MultiImageEffect
    {
    public:
        // The copy needs an image from after the HUD, and one from this place
        HudInputEffect(LogicalDevice*                          pLogicalDevice,
                       VkFormat                                format,
                       std::vector<VkImage>                    finishedImages,
                       std::vector<VkImage>                    outputImages,
                       const HudCopy&                          copy,
                       HudCopyPlace                            place,
                       bool                                    isCopyFlipped,
                       std::shared_ptr<const ColorCurveBuffer> pCurves);
    };
} // namespace vkBasalt

#endif // EFFECT_HUD_INPUT_HPP_INCLUDED
