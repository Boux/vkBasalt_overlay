#include "effect_hud_mask.hpp"

#include <array>

#include "descriptor_set.hpp"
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
                                 std::vector<VkImage> outputImages)
        : imagesWithoutHud(imagesWithoutHud), finishedImages(finishedImages)
    {
        vertexCode   = full_screen_triangle_vert;
        fragmentCode = hud_mask_frag;

        viewsWithoutHud = createImageViews(pLogicalDevice, format, imagesWithoutHud);
        finishedViews   = createImageViews(pLogicalDevice, format, finishedImages);

        maskDescriptorSetLayout = createImageSamplerDescriptorSetLayout(pLogicalDevice, 2);
        descriptorSetLayouts.push_back(maskDescriptorSetLayout);

        const uint32_t imageCount = viewsWithoutHud.size() + finishedViews.size();
        maskDescriptorPool        = createDescriptorPool(pLogicalDevice, {{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, imageCount}});

        init(pLogicalDevice, format, imageExtent, imagesWithEffects, outputImages);

        maskDescriptorSets = allocateAndWriteImageSamplerDescriptorSets(
            pLogicalDevice, maskDescriptorPool, maskDescriptorSetLayout, {sampler, sampler}, {viewsWithoutHud, finishedViews});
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

    void HudMaskEffect::applyEffect(uint32_t imageIndex, VkCommandBuffer commandBuffer)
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

        std::array<VkImageMemoryBarrier, 2> barriers = {barrier, barrier};
        barriers[0].image                            = imagesWithoutHud[imageIndex];
        barriers[1].image                            = finishedImages[imageIndex];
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
