#include "effect_multi_image.hpp"

#include "descriptor_set.hpp"
#include "image_view.hpp"

namespace vkBasalt
{
    void MultiImageEffect::init(LogicalDevice*                          pLogicalDevice,
                                VkFormat                                format,
                                VkExtent2D                              imageExtent,
                                std::vector<VkImage>                    inputImages,
                                std::vector<VkImage>                    outputImages,
                                std::vector<MoreImages>                 newMoreImages,
                                std::shared_ptr<const ColorCurveBuffer> pNewCurves)
    {
        moreImages = std::move(newMoreImages);
        pCurves    = std::move(pNewCurves);
        for (const MoreImages& more : moreImages)
            moreViews.push_back(createImageViews(pLogicalDevice, more.format, more.images));

        moreDescriptorSetLayout = createImageSamplerDescriptorSetLayout(pLogicalDevice, moreImages.size());
        descriptorSetLayouts.push_back(moreDescriptorSetLayout);
        if (pCurves)
            descriptorSetLayouts.push_back(pCurves->getLayout());

        const uint32_t descriptorCount = moreImages.size() * inputImages.size();
        moreDescriptorPool             = createDescriptorPool(pLogicalDevice, {{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, descriptorCount}});

        SimpleEffect::init(pLogicalDevice, format, imageExtent, inputImages, outputImages);

        moreDescriptorSets = allocateAndWriteImageSamplerDescriptorSets(
            pLogicalDevice, moreDescriptorPool, moreDescriptorSetLayout, std::vector<VkSampler>(moreViews.size(), sampler), moreViews);
    }

    MultiImageEffect::~MultiImageEffect()
    {
        for (const std::vector<VkImageView>& views : moreViews)
        {
            for (VkImageView view : views)
                pLogicalDevice->vkd.DestroyImageView(pLogicalDevice->device, view, nullptr);
        }
        pLogicalDevice->vkd.DestroyDescriptorSetLayout(pLogicalDevice->device, moreDescriptorSetLayout, nullptr);
        pLogicalDevice->vkd.DestroyDescriptorPool(pLogicalDevice->device, moreDescriptorPool, nullptr);
    }

    std::vector<VkImageMemoryBarrier> MultiImageEffect::getBarriers(uint32_t imageIndex) const
    {
        VkImageMemoryBarrier barrier = {};
        barrier.sType                = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        barrier.srcAccessMask        = VK_ACCESS_MEMORY_WRITE_BIT;
        barrier.dstAccessMask        = VK_ACCESS_SHADER_READ_BIT;
        barrier.newLayout            = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        barrier.srcQueueFamilyIndex  = VK_QUEUE_FAMILY_IGNORED;
        barrier.dstQueueFamilyIndex  = VK_QUEUE_FAMILY_IGNORED;
        barrier.subresourceRange     = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};

        std::vector<VkImageMemoryBarrier> barriers;
        for (const MoreImages& more : moreImages)
        {
            barrier.oldLayout = more.layout;
            barrier.image     = more.images[imageIndex];
            barriers.push_back(barrier);
        }
        return barriers;
    }

    void MultiImageEffect::applyEffect(uint32_t imageIndex, VkCommandBuffer commandBuffer)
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

        std::vector<VkDescriptorSet> sets = {moreDescriptorSets[imageIndex]};
        if (pCurves)
            sets.push_back(pCurves->getDescriptorSet(imageIndex));
        pLogicalDevice->vkd.CmdBindDescriptorSets(
            commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelineLayout, 1, sets.size(), sets.data(), 0, nullptr);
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
