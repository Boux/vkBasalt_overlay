#include "effect_hud_mask.hpp"

#include <array>

#include "format.hpp"
#include "shader_sources.hpp"

namespace vkBasalt
{
    HudMaskEffect::HudMaskEffect(LogicalDevice*                          pLogicalDevice,
                                 VkFormat                                format,
                                 VkExtent2D                              imageExtent,
                                 std::vector<VkImage>                    imagesWithEffects,
                                 std::vector<VkImage>                    imagesWithoutHud,
                                 std::vector<VkImage>                    finishedImages,
                                 std::vector<VkImage>                    outputImages,
                                 const HudCanvas*                        pCanvas,
                                 bool                                    isCanvasFlipped,
                                 std::shared_ptr<const ColorCurveBuffer> pCurves)
    {
        vertexCode   = full_screen_triangle_vert;
        fragmentCode = !pCanvas ? hud_mask_frag : pCurves ? hud_canvas_colors_frag : hud_canvas_frag;

        const std::array<VkBool32, 2>                 options    = {isCanvasFlipped, pCanvas && isSRGB(pCanvas->format)};
        const std::array<VkSpecializationMapEntry, 2> mapEntries = {{{0, 0, sizeof(VkBool32)}, {1, sizeof(VkBool32), sizeof(VkBool32)}}};
        VkSpecializationInfo specializationInfo = {mapEntries.size(), mapEntries.data(), sizeof(options), options.data()};
        if (pCanvas)
            pFragmentSpecInfo = &specializationInfo;

        const size_t            imageCount = finishedImages.size();
        std::vector<MoreImages> moreImages = {{std::move(imagesWithoutHud), format, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR},
                                              {std::move(finishedImages), format, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR}};
        for (uint32_t i = 0; pCanvas && i < HudCanvas::IMAGE_COUNT; i++)
            moreImages.push_back({std::vector<VkImage>(imageCount, pCanvas->getImage(i)), pCanvas->format, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL});

        init(pLogicalDevice, format, imageExtent, imagesWithEffects, outputImages, moreImages, pCanvas ? pCurves : nullptr);
    }
} // namespace vkBasalt
