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

#include "effect_timer.hpp"
#include "effects/effect.hpp"
namespace vkBasalt
{

    // What vkBasalt submits when the game presents
    struct PresentCommands
    {
        std::vector<VkCommandBuffer> commandBuffers;
        VkFence                      fence = VK_NULL_HANDLE;
    };

    // An effect that's recorded separately from the ones in LogicalSwapchain::effects
    struct RecordedEffect
    {
        std::shared_ptr<Effect>      pEffect;
        std::vector<VkCommandBuffer> commandBuffers;  // One for each swapchain image
    };

    std::vector<VkCommandBuffer> allocateCommandBuffer(LogicalDevice* pLogicalDevice, uint32_t count);

    // One command buffer for each swapchain image
    std::vector<VkCommandBuffer> recordEffect(LogicalDevice* pLogicalDevice, uint32_t count, const std::shared_ptr<Effect>& pEffect);

    void freeCommandBuffers(LogicalDevice* pLogicalDevice, std::vector<VkCommandBuffer>& commandBuffers);

    // The GPU has to be done with it
    void destroyEffect(LogicalDevice* pLogicalDevice, RecordedEffect& effect);

    // The effect index is the one of their input and output images. The timer has its own, one for each swapchain image
    void writeCommandBuffer(LogicalDevice*                              pLogicalDevice,
                            const std::vector<std::shared_ptr<Effect>>& effects,
                            uint32_t                                    effectImageIndex,
                            VkCommandBuffer                             commandBuffer,
                            const EffectTimer*                          pTimer          = nullptr,
                            uint32_t                                    timerImageIndex = 0);

    void writeCommandBuffers(LogicalDevice*                                 pLogicalDevice,
                             std::vector<std::shared_ptr<vkBasalt::Effect>> effects,
                             VkImageView                                    depthImageView,
                             std::vector<VkCommandBuffer>                   commandBuffers);

    std::vector<VkSemaphore> createSemaphores(LogicalDevice* pLogicalDevice, uint32_t count);
} // namespace vkBasalt

#endif // COMMAND_BUFFER_HPP_INCLUDED
