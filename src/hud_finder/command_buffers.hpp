#ifndef COMMAND_BUFFERS_HPP_INCLUDED
#define COMMAND_BUFFERS_HPP_INCLUDED

#include "depth_finder/depth_commands.hpp"
#include "hud_finder/draw_state.hpp"
#include "hud_finder/hud_commands.hpp"
#include "logical_device.hpp"
#include "vulkan_include.hpp"

namespace vkBasalt
{
    // The game only uses a command buffer in one thread at a time, so this needs no lock
    struct TrackedCommandBuffer
    {
        LogicalDevice* pLogicalDevice = nullptr;
        VkCommandPool  commandPool    = VK_NULL_HANDLE;
        DrawState      drawState;
        HudCommands    hudCommands;
        DepthCommands  depthCommands;
    };

    void addCommandBuffers(LogicalDevice* pLogicalDevice, VkCommandPool commandPool, uint32_t count, const VkCommandBuffer* pCommandBuffers);
    void removeCommandBuffers(uint32_t count, const VkCommandBuffer* pCommandBuffers);
    void removeCommandPool(LogicalDevice* pLogicalDevice, VkCommandPool commandPool);
    void removeCommandBuffersOf(LogicalDevice* pLogicalDevice);

    // The game calls this for every draw. Nothing in it can have a destructor, see callBeforeThreadExit
    TrackedCommandBuffer& getTrackedCommandBuffer(VkCommandBuffer commandBuffer);
} // namespace vkBasalt

#endif // COMMAND_BUFFERS_HPP_INCLUDED
