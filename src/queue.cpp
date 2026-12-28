#include "queue.hpp"

namespace vkBasalt
{
    std::unique_lock<std::mutex> lockQueue(LogicalDevice* pLogicalDevice, VkQueue queue)
    {
        if (queue != pLogicalDevice->queue)
            return {};
        return std::unique_lock<std::mutex>(pLogicalDevice->queueLock);
    }

    VkResult submitToQueue(LogicalDevice* pLogicalDevice, const VkSubmitInfo& submitInfo, VkFence fence)
    {
        auto lock = lockQueue(pLogicalDevice, pLogicalDevice->queue);
        return pLogicalDevice->vkd.QueueSubmit(pLogicalDevice->queue, 1, &submitInfo, fence);
    }

    void waitForQueue(LogicalDevice* pLogicalDevice)
    {
        if (!pLogicalDevice->queue)
            return;

        VkFenceCreateInfo fenceInfo = {};
        fenceInfo.sType             = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;

        VkFence  fence;
        VkResult result = pLogicalDevice->vkd.CreateFence(pLogicalDevice->device, &fenceInfo, nullptr, &fence);
        ASSERT_VULKAN(result);
        if (result != VK_SUCCESS)
            return;

        // Without any submits, the fence signals once everything already on the queue is done
        {
            auto lock = lockQueue(pLogicalDevice, pLogicalDevice->queue);
            result    = pLogicalDevice->vkd.QueueSubmit(pLogicalDevice->queue, 0, nullptr, fence);
        }
        if (result == VK_SUCCESS)
            result = pLogicalDevice->vkd.WaitForFences(pLogicalDevice->device, 1, &fence, VK_TRUE, UINT64_MAX);
        ASSERT_VULKAN(result);

        pLogicalDevice->vkd.DestroyFence(pLogicalDevice->device, fence, nullptr);
    }
} // namespace vkBasalt
