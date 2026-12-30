#include "depth_finder/depth_input.hpp"

#include <utility>

#include "command_buffer.hpp"
#include "logger.hpp"

namespace vkBasalt
{
    void DepthInput::setCopy(LogicalDevice* pLogicalDevice, std::shared_ptr<const DepthCopy> pNewCopy)
    {
        destroy(pLogicalDevice);
        if (!pNewCopy)
            return;

        pCopy          = std::move(pNewCopy);
        missedFrames   = FRAMES_BEFORE_CLEAR;
        commandBuffers = allocateCommandBuffer(pLogicalDevice, COMMAND_COUNT);

        VkCommandBufferBeginInfo beginInfo = {};
        beginInfo.sType                    = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        beginInfo.flags                    = VK_COMMAND_BUFFER_USAGE_SIMULTANEOUS_USE_BIT;
        for (VkCommandBuffer commandBuffer : commandBuffers)
        {
            VkResult result = pLogicalDevice->vkd.BeginCommandBuffer(commandBuffer, &beginInfo);
            ASSERT_VULKAN(result);
        }

        pCopy->recordMove(commandBuffers[MOVE]);
        pCopy->recordClear(commandBuffers[CLEAR_TO_0], 0.0f);
        pCopy->recordClear(commandBuffers[CLEAR_TO_1], 1.0f);

        for (VkCommandBuffer commandBuffer : commandBuffers)
        {
            VkResult result = pLogicalDevice->vkd.EndCommandBuffer(commandBuffer);
            ASSERT_VULKAN(result);
        }
    }

    void DepthInput::draw(const DepthFrame& frame, bool isReversed, PresentCommands& commands)
    {
        if (!pCopy)
            return;

        if (frame.pCopy == pCopy && frame.place)
        {
            missedFrames = 0;
            isCleared    = false;
            if (*frame.place == FROM_MIDDLE)
                commands.commandBuffers.push_back(commandBuffers[MOVE]);
            return;
        }

        if (isCleared || ++missedFrames < FRAMES_BEFORE_CLEAR)
            return;

        // Everything is far away in a menu without the world
        isCleared = true;
        commands.commandBuffers.push_back(commandBuffers[isReversed ? CLEAR_TO_0 : CLEAR_TO_1]);
    }

    void DepthInput::destroy(LogicalDevice* pLogicalDevice)
    {
        freeCommandBuffers(pLogicalDevice, commandBuffers);
        pCopy        = nullptr;
        missedFrames = 0;
        isCleared    = false;
    }
} // namespace vkBasalt
