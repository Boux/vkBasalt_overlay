#ifndef QUEUE_HPP_INCLUDED
#define QUEUE_HPP_INCLUDED
#include <mutex>

#include "vulkan_include.hpp"

#include "logical_device.hpp"

namespace vkBasalt
{
    // vkBasalt submits to the game's graphics queue, and a queue can only be used by one thread at a time.
    // Every use of that queue has to hold this lock, for other queues the returned lock is empty.
    std::unique_lock<std::mutex> lockQueue(LogicalDevice* pLogicalDevice, VkQueue queue);

    VkResult submitToQueue(LogicalDevice* pLogicalDevice, const VkSubmitInfo& submitInfo, VkFence fence = VK_NULL_HANDLE);

    // Like vkQueueWaitIdle, but the game can keep submitting while we wait
    void waitForQueue(LogicalDevice* pLogicalDevice);
} // namespace vkBasalt

#endif // QUEUE_HPP_INCLUDED
