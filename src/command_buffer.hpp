#ifndef COMMAND_BUFFER_HPP_INCLUDED
#define COMMAND_BUFFER_HPP_INCLUDED
#include <vector>
#include <fstream>
#include <string>
#include <iostream>
#include <vector>
#include <memory>

#include "vulkan_include.hpp"

#include "logical_device.hpp"

#include "effects/effect.hpp"
namespace vkBasalt
{

    // What vkBasalt submits when the game presents
    struct PresentCommands
    {
        std::vector<VkCommandBuffer> commandBuffers;
        VkFence                      fence = VK_NULL_HANDLE;
    };

    std::vector<VkCommandBuffer> allocateCommandBuffer(LogicalDevice* pLogicalDevice, uint32_t count);

    // One command buffer for each swapchain image
    std::vector<VkCommandBuffer> recordEffect(LogicalDevice* pLogicalDevice, uint32_t count, const std::shared_ptr<Effect>& pEffect);

    void freeCommandBuffers(LogicalDevice* pLogicalDevice, std::vector<VkCommandBuffer>& commandBuffers);

    void writeCommandBuffers(LogicalDevice*                                 pLogicalDevice,
                             std::vector<std::shared_ptr<vkBasalt::Effect>> effects,
                             VkImage                                        depthImage,
                             VkImageView                                    depthImageView,
                             VkFormat                                       depthFormat,
                             std::vector<VkCommandBuffer>                   commandBuffers);

    std::vector<VkSemaphore> createSemaphores(LogicalDevice* pLogicalDevice, uint32_t count);
} // namespace vkBasalt

#endif // COMMAND_BUFFER_HPP_INCLUDED
