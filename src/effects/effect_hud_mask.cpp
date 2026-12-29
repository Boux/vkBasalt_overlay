#include "effect_hud_mask.hpp"

#include <array>

#include "descriptor_set.hpp"
#include "format.hpp"
#include "image_view.hpp"
#include "shader_sources.hpp"

namespace vkBasalt
{
    HudMaskEffect::HudMaskEffect(LogicalDevice*       pLogicalDevice,
                                 VkFormat             format,
                                 VkExtent2D           imageExtent,
                                 std::vector<VkImage> imagesWithEffects,
                                 std::vector<VkImage> imagesWithoutHud,
                                 std::vector<VkImage> finishedImages,
                                 std::vector<VkImage> outputImages,
                                 const HudCanvas*     pCanvas,
                                 bool                 isCanvasFlipped)
        : pCanvas(pCanvas), imagesWithoutHud(imagesWithoutHud), finishedImages(finishedImages)
    {
        vertexCode   = full_screen_triangle_vert;
        fragmentCode = pCanvas ? hud_canvas_frag : hud_mask_frag;

        const std::array<VkBool32, 2>                 options    = {isCanvasFlipped, pCanvas && isSRGB(pCanvas->format)};
        const std::array<VkSpecializationMapEntry, 2> mapEntries = {{{0, 0, sizeof(VkBool32)}, {1, sizeof(VkBool32), sizeof(VkBool32)}}};
        VkSpecializationInfo specializationInfo = {mapEntries.size(), mapEntries.data(), sizeof(options), options.data()};
        if (pCanvas)
            pFragmentSpecInfo = &specializationInfo;

        viewsWithoutHud = createImageViews(pLogicalDevice, format, imagesWithoutHud);
        finishedViews   = createImageViews(pLogicalDevice, format, finishedImages);

        std::vector<std::vector<VkImageView>> maskViews = {viewsWithoutHud, finishedViews};
        for (uint32_t i = 0; pCanvas && i < HudCanvas::IMAGE_COUNT; i++)
            maskViews.push_back(std::vector<VkImageView>(finishedViews.size(), pCanvas->getView(i)));

        maskDescriptorSetLayout = createImageSamplerDescriptorSetLayout(pLogicalDevice, maskViews.size());
        descriptorSetLayouts.push_back(maskDescriptorSetLayout);

        const uint32_t descriptorCount = maskViews.size() * finishedViews.size();
        maskDescriptorPool             = createDescriptorPool(pLogicalDevice, {{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, descriptorCount}});

        init(pLogicalDevice, format, imageExtent, imagesWithEffects, outputImages);

        maskDescriptorSets = allocateAndWriteImageSamplerDescriptorSets(
            pLogicalDevice, maskDescriptorPool, maskDescriptorSetLayout, std::vector<VkSampler>(maskViews.size(), sampler), maskViews);
    }

    HudMaskEffect::~HudMaskEffect()
    {
        for (const std::vector<VkImageView>& views : {viewsWithoutHud, finishedViews})
        {
            for (VkImageView view : views)
                pLogicalDevice->vkd.DestroyImageView(pLogicalDevice->device, view, nullptr);
        }
        pLogicalDevice->vkd.DestroyDescriptorSetLayout(pLogicalDevice->device, maskDescriptorSetLayout, nullptr);
        pLogicalDevice->vkd.DestroyDescriptorPool(pLogicalDevice->device, maskDescriptorPool, nullptr);
    }

    std::vector<VkImageMemoryBarrier> HudMaskEffect::getBarriers(uint32_t imageIndex) const
    {
        VkImageMemoryBarrier barrier = {};
        barrier.sType                = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        barrier.srcAccessMask        = VK_ACCESS_MEMORY_WRITE_BIT;
        barrier.dstAccessMask        = VK_ACCESS_SHADER_READ_BIT;
        barrier.oldLayout            = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
        barrier.newLayout            = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        barrier.srcQueueFamilyIndex  = VK_QUEUE_FAMILY_IGNORED;
        barrier.dstQueueFamilyIndex  = VK_QUEUE_FAMILY_IGNORED;
        barrier.subresourceRange     = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};

        std::vector<VkImageMemoryBarrier> barriers = {barrier, barrier};
        barriers[0].image                          = imagesWithoutHud[imageIndex];
        barriers[1].image                          = finishedImages[imageIndex];

        barrier.oldLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        for (uint32_t i = 0; pCanvas && i < HudCanvas::IMAGE_COUNT; i++)
        {
            barrier.image = pCanvas->getImage(i);
            barriers.push_back(barrier);
        }
        return barriers;
    }

    void HudMaskEffect::applyEffect(uint32_t imageIndex, VkCommandBuffer commandBuffer)
    {
        std::vector<VkImageMemoryBarrier> barriers = getBarriers(imageIndex);
        pLogicalDevice->vkd.CmdPipelineBarrier(commandBuffer,
                                               VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                                               VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                                               0,
                                               0,
                                               nullptr,
                                               0,
                                               nullptr,
                                               barriers.size(),
                                               barriers.data());

        pLogicalDevice->vkd.CmdBindDescriptorSets(
            commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelineLayout, 1, 1, &maskDescriptorSets[imageIndex], 0, nullptr);
        SimpleEffect::applyEffect(imageIndex, commandBuffer);

        for (VkImageMemoryBarrier& reversed : barriers)
        {
            std::swap(reversed.oldLayout, reversed.newLayout);
            reversed.srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
            reversed.dstAccessMask = 0;
        }
        pLogicalDevice->vkd.CmdPipelineBarrier(commandBuffer,
                                               VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                                               VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                                               0,
                                               0,
                                               nullptr,
                                               0,
                                               nullptr,
                                               barriers.size(),
                                               barriers.data());
    }
} // namespace vkBasalt
