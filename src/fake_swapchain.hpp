#ifndef FAKE_SWAPCHAIN_HPP_INCLUDED
#define FAKE_SWAPCHAIN_HPP_INCLUDED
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
    // The effects of a chain run one after another on the same queue, so they can take turns with two images.
    // This relies on the barriers of every effect waiting for whatever used its output image before.
    constexpr uint32_t INTERMEDIATE_IMAGE_COUNT = 2;

    // Throws if it fails
    std::vector<VkImage> createFakeSwapchainImages(LogicalDevice*           pLogicalDevice,
                                                   VkSwapchainCreateInfoKHR swapchainCreateInfo,
                                                   uint32_t                 count,
                                                   VkDeviceMemory&          deviceMemory);
}

#endif // FAKE_SWAPCHAIN_HPP_INCLUDED
