#ifndef EFFECT_HUD_MASK_HPP_INCLUDED
#define EFFECT_HUD_MASK_HPP_INCLUDED

#include <memory>
#include <vector>

#include "vulkan_include.hpp"

#include "effect_multi_image.hpp"
#include "hud_finder/hud_canvas.hpp"
#include "logical_device.hpp"

namespace vkBasalt
{
    // Runs after the other effects and puts the HUD of the finished image back. With a canvas, the effects also stay visible
    // behind see-through parts of the HUD.
    class HudMaskEffect : public MultiImageEffect
    {
    public:
        // The curves are only used with a canvas, for games that change the colors after the HUD. Both can be null
        HudMaskEffect(LogicalDevice*                          pLogicalDevice,
                      VkFormat                                format,
                      VkExtent2D                              imageExtent,
                      std::vector<VkImage>                    imagesWithEffects,
                      std::vector<VkImage>                    imagesWithoutHud,
                      std::vector<VkImage>                    finishedImages,
                      std::vector<VkImage>                    outputImages,
                      const HudCanvas*                        pCanvas,
                      bool                                    isCanvasFlipped,
                      std::shared_ptr<const ColorCurveBuffer> pCurves);
    };
} // namespace vkBasalt

#endif // EFFECT_HUD_MASK_HPP_INCLUDED
