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

    void writeCommandBuffers(LogicalDevice*                                 pLogicalDevice,
                             std::vector<std::shared_ptr<vkBasalt::Effect>> effects,
                             VkImageView                                    depthImageView,
                             std::vector<VkCommandBuffer>                   commandBuffers,
                             const EffectTimer*                             pTimer)
    {
        VkCommandBufferBeginInfo beginInfo = {};

        beginInfo.sType            = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        beginInfo.pNext            = nullptr;
        beginInfo.flags            = VK_COMMAND_BUFFER_USAGE_SIMULTANEOUS_USE_BIT;
        beginInfo.pInheritanceInfo = nullptr;

        for (auto& effect : effects)
        {
            effect->useDepthImage(depthImageView);
        }

        for (uint32_t i = 0; i < commandBuffers.size(); i++)
        {

            VkResult result = pLogicalDevice->vkd.BeginCommandBuffer(commandBuffers[i], &beginInfo);
            ASSERT_VULKAN(result);

            if (pTimer)
                pTimer->recordStart(pLogicalDevice, commandBuffers[i], i);

            for (uint32_t j = 0; j < effects.size(); j++)
            {
                Logger::debug("before applying effect " + convertToString(effects[j]));
                effects[j]->applyEffect(i, commandBuffers[i]);
                if (pTimer)
                    pTimer->recordEffectEnd(pLogicalDevice, commandBuffers[i], i, j);
            }

            result = pLogicalDevice->vkd.EndCommandBuffer(commandBuffers[i]);
            ASSERT_VULKAN(result);
        }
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
