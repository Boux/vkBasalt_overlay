#ifndef DESCRIPTOR_SET_HPP_INCLUDED
#define DESCRIPTOR_SET_HPP_INCLUDED
#include <vector>
#include <fstream>
#include <string>
#include <iostream>
#include <vector>
#include <memory>

#include "vulkan_include.hpp"

#include "logical_device.hpp"

namespace vkBasalt
{
    VkDescriptorPool createDescriptorPool(LogicalDevice* pLogicalDevice, const std::vector<VkDescriptorPoolSize>& poolSizes);

    VkDescriptorSetLayout createUniformBufferDescriptorSetLayout(LogicalDevice* pLogicalDevice);

    VkDescriptorSet writeBufferDescriptorSet(LogicalDevice*        pLogicalDevice,
                                             VkDescriptorPool      descriptorPool,
                                             VkDescriptorSetLayout descriptorSetLayout,
                                             VkBuffer              buffer,
                                             VkDeviceSize          offset = 0,
                                             VkDeviceSize          range  = VK_WHOLE_SIZE);

    VkDescriptorSetLayout createImageSamplerDescriptorSetLayout(LogicalDevice* pLogicalDevice, uint32_t count);

    // For images that compute shaders write to. They have to be in VK_IMAGE_LAYOUT_GENERAL
    VkDescriptorSetLayout createStorageImageDescriptorSetLayout(LogicalDevice* pLogicalDevice, uint32_t count);

    VkDescriptorSet writeStorageImageDescriptorSet(LogicalDevice*                  pLogicalDevice,
                                                   VkDescriptorPool                descriptorPool,
                                                   VkDescriptorSetLayout           descriptorSetLayout,
                                                   const std::vector<VkImageView>& imageViews);

    // Without layouts, all images are in VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL
    std::vector<VkDescriptorSet> allocateAndWriteImageSamplerDescriptorSets(LogicalDevice*                        pLogicalDevice,
                                                                            VkDescriptorPool                      descriptorPool,
                                                                            VkDescriptorSetLayout                 descriptorSetLayout,
                                                                            std::vector<VkSampler>                samplers,
                                                                            std::vector<std::vector<VkImageView>> imageViewsVectors,
                                                                            const std::vector<VkImageLayout>&     layouts = {});
} // namespace vkBasalt

#endif // DESCRIPTOR_SET_HPP_INCLUDED
