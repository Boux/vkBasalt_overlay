#include "effect_hud_input.hpp"

#include "format.hpp"
#include "shader_sources.hpp"

namespace vkBasalt
{
    HudInputEffect::HudInputEffect(LogicalDevice*                          pLogicalDevice,
                                   VkFormat                                format,
                                   std::vector<VkImage>                    finishedImages,
                                   std::vector<VkImage>                    outputImages,
                                   const HudCopy&                          copy,
                                   HudCopyPlace                            place,
                                   bool                                    isCopyFlipped,
                                   std::shared_ptr<const ColorCurveBuffer> pCurves)
    {
        vertexCode   = full_screen_triangle_vert;
        fragmentCode = hud_input_frag;

        const VkBool32                 isFlipped          = isCopyFlipped;
        const VkSpecializationMapEntry mapEntry           = {0, 0, sizeof(isFlipped)};
        VkSpecializationInfo           specializationInfo = {1, &mapEntry, sizeof(isFlipped), &isFlipped};
        pFragmentSpecInfo                                 = &specializationInfo;

        std::vector<MoreImages> moreImages;
        for (HudCopyPlace copyPlace : {place, AFTER_HUD})
            moreImages.push_back({std::vector<VkImage>(finishedImages.size(), copy.getImage(copyPlace)),
                                  convertToUNORM(copy.getFormat(copyPlace)),
                                  VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL});

        init(pLogicalDevice, format, copy.spot.extent, finishedImages, outputImages, moreImages, std::move(pCurves));
    }
} // namespace vkBasalt
