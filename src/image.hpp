#ifndef IMAGE_HPP_INCLUDED
#define IMAGE_HPP_INCLUDED
#include <vector>
#include <fstream>
#include <string>
#include <iostream>
#include <vector>
#include <cstring>
#include <memory>

#include "vulkan_include.hpp"

#include "logical_device.hpp"

namespace vkBasalt
{
    // Throws if it fails, and leaves nothing behind
    std::vector<VkImage> createImages(LogicalDevice*           pLogicalDevice,
                                      uint32_t                 count,
                                      const VkImageCreateInfo& imageCreateInfo,
                                      VkMemoryPropertyFlags    properties,
                                      VkDeviceMemory&          imageMemory);

    std::vector<VkImage> createImages(LogicalDevice*        pLogicalDevice,
                                      uint32_t              count,
                                      VkExtent3D            extent,
                                      VkFormat              format,
                                      VkImageUsageFlags     usage,
                                      VkMemoryPropertyFlags properties,
                                      VkDeviceMemory&       imageMemory,
                                      uint32_t              mipLevels = 1);

    void uploadToImage(
        LogicalDevice* pLogicalDevice, VkImage image, VkExtent3D extent, uint32_t size, const unsigned char* writeData, uint32_t mipLevels = 1);

    // Fills all levels with zeros. The images are in SHADER_READ_ONLY_OPTIMAL afterwards
    void clearNewImages(LogicalDevice* pLogicalDevice, const std::vector<VkImage>& images, uint32_t mipLevels = 1);

    // Both images have this layout before and after the copy
    void copyImage(LogicalDevice* pLogicalDevice, VkCommandBuffer commandBuffer, VkImage source, VkImage target, VkExtent2D extent, VkImageLayout layout);

    void generateMipMaps(LogicalDevice* pLogicalDevice, VkCommandBuffer commandBuffer, VkImage image, VkExtent3D extent, uint32_t mipLevels);
} // namespace vkBasalt

#endif // IMAGE_HPP_INCLUDED
