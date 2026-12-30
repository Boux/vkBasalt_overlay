#include "command_buffer.hpp"

#include "util.hpp"

namespace vkBasalt
{
    std::vector<VkCommandBuffer> allocateCommandBuffer(LogicalDevice* pLogicalDevice, uint32_t count)
    {
        std::vector<VkCommandBuffer> commandBuffers(count);

        VkCommandBufferAllocateInfo allocInfo;
        allocInfo.sType              = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        allocInfo.pNext              = nullptr;
        allocInfo.level              = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        allocInfo.commandPool        = pLogicalDevice->commandPool;
        allocInfo.commandBufferCount = count;

        VkResult result = pLogicalDevice->vkd.AllocateCommandBuffers(pLogicalDevice->device, &allocInfo, commandBuffers.data());
        ASSERT_VULKAN(result);
        for (uint32_t i = 0; i < count; i++)
        {
            // initialize dispatch tables for commandBuffers since the are dispatchable objects
            initializeDispatchTable(commandBuffers[i], pLogicalDevice->device);
        }

        return commandBuffers;
    }

    std::vector<VkCommandBuffer> recordEffect(LogicalDevice* pLogicalDevice, uint32_t count, const std::shared_ptr<Effect>& pEffect)
    {
        std::vector<VkCommandBuffer> commandBuffers = allocateCommandBuffer(pLogicalDevice, count);
        writeCommandBuffers(pLogicalDevice, {pEffect}, VK_NULL_HANDLE, commandBuffers);
        return commandBuffers;
    }

    void freeCommandBuffers(LogicalDevice* pLogicalDevice, std::vector<VkCommandBuffer>& commandBuffers)
    {
        if (!commandBuffers.empty())
            pLogicalDevice->vkd.FreeCommandBuffers(
                pLogicalDevice->device, pLogicalDevice->commandPool, commandBuffers.size(), commandBuffers.data());
        commandBuffers.clear();
    }

    void destroyEffect(LogicalDevice* pLogicalDevice, RecordedEffect& effect)
    {
        freeCommandBuffers(pLogicalDevice, effect.commandBuffers);
        effect.pEffect = nullptr;
    }

    void writeCommandBuffer(LogicalDevice*                              pLogicalDevice,
                            const std::vector<std::shared_ptr<Effect>>& effects,
                            uint32_t                                    effectImageIndex,
                            VkCommandBuffer                             commandBuffer,
                            const EffectTimer*                          pTimer,
                            uint32_t                                    timerImageIndex)
    {
        VkCommandBufferBeginInfo beginInfo = {};

        beginInfo.sType            = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        beginInfo.pNext            = nullptr;
        beginInfo.flags            = VK_COMMAND_BUFFER_USAGE_SIMULTANEOUS_USE_BIT;
        beginInfo.pInheritanceInfo = nullptr;

        VkResult result = pLogicalDevice->vkd.BeginCommandBuffer(commandBuffer, &beginInfo);
        ASSERT_VULKAN(result);

        if (pTimer)
            pTimer->recordStart(pLogicalDevice, commandBuffer, timerImageIndex);

        for (uint32_t i = 0; i < effects.size(); i++)
        {
            Logger::debug("before applying effect " + convertToString(effects[i]));
            effects[i]->applyEffect(effectImageIndex, commandBuffer);
            if (pTimer)
                pTimer->recordEffectEnd(pLogicalDevice, commandBuffer, timerImageIndex, i);
        }

        result = pLogicalDevice->vkd.EndCommandBuffer(commandBuffer);
        ASSERT_VULKAN(result);
    }

    void writeCommandBuffers(LogicalDevice*                                 pLogicalDevice,
                             std::vector<std::shared_ptr<vkBasalt::Effect>> effects,
                             VkImageView                                    depthImageView,
                             std::vector<VkCommandBuffer>                   commandBuffers)
    {
        for (auto& effect : effects)
        {
            effect->useDepthImage(depthImageView);
        }

        for (uint32_t i = 0; i < commandBuffers.size(); i++)
            writeCommandBuffer(pLogicalDevice, effects, i, commandBuffers[i]);
    }

    std::vector<VkSemaphore> createSemaphores(LogicalDevice* pLogicalDevice, uint32_t count)
    {
        std::vector<VkSemaphore> semaphores(count);
        VkSemaphoreCreateInfo    info;
        info.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
        info.pNext = nullptr;
        info.flags = 0;

        for (uint32_t i = 0; i < count; i++)
        {
            pLogicalDevice->vkd.CreateSemaphore(pLogicalDevice->device, &info, nullptr, &semaphores[i]);
        }
        return semaphores;
    }

} // namespace vkBasalt
