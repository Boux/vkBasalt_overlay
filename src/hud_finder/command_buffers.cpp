#include "hud_finder/command_buffers.hpp"

#include <algorithm>
#include <atomic>
#include <memory>
#include <mutex>
#include <unordered_map>

#include "hud_finder/recent_lookups.hpp"
#include "thread_exit.hpp"

namespace vkBasalt
{
    namespace
    {
        using scoped_lock = std::lock_guard<std::mutex>;

        // Never destroyed: the game's threads can still call Vulkan while it exits
        std::mutex& mutex          = *new std::mutex();
        auto&       commandBuffers = *new std::unordered_map<VkCommandBuffer, std::unique_ptr<TrackedCommandBuffer>>();

        std::atomic<uint32_t> version = 1;

        constinit thread_local RecentLookups<VkCommandBuffer, TrackedCommandBuffer*, 16> recentCommandBuffers = {};

        TrackedCommandBuffer* VKAPI_CALL lookUpCommandBuffer(VkCommandBuffer commandBuffer)
        {
            LogicalDevice* pLogicalDevice = findDevice(commandBuffer);

            scoped_lock                            l(mutex);
            std::unique_ptr<TrackedCommandBuffer>& pTracked = commandBuffers[commandBuffer];
            if (!pTracked)
                pTracked = std::make_unique<TrackedCommandBuffer>(TrackedCommandBuffer{pLogicalDevice});
            return pTracked.get();
        }
    } // namespace

    void addCommandBuffers(LogicalDevice* pLogicalDevice, VkCommandPool commandPool, uint32_t count, const VkCommandBuffer* pCommandBuffers)
    {
        scoped_lock l(mutex);
        std::for_each_n(pCommandBuffers, count, [&](VkCommandBuffer commandBuffer) {
            commandBuffers[commandBuffer] = std::make_unique<TrackedCommandBuffer>(TrackedCommandBuffer{pLogicalDevice, commandPool});
        });
        version++;
    }

    void removeCommandBuffers(uint32_t count, const VkCommandBuffer* pCommandBuffers)
    {
        scoped_lock l(mutex);
        std::for_each_n(pCommandBuffers, count, [](VkCommandBuffer commandBuffer) { commandBuffers.erase(commandBuffer); });
        version++;
    }

    void removeCommandPool(LogicalDevice* pLogicalDevice, VkCommandPool commandPool)
    {
        scoped_lock l(mutex);
        std::erase_if(commandBuffers, [&](const auto& entry) {
            return entry.second->pLogicalDevice == pLogicalDevice && entry.second->commandPool == commandPool;
        });
        version++;
    }

    void removeCommandBuffersOf(LogicalDevice* pLogicalDevice)
    {
        scoped_lock l(mutex);
        std::erase_if(commandBuffers, [&](const auto& entry) { return entry.second->pLogicalDevice == pLogicalDevice; });
        version++;
    }

    TrackedCommandBuffer& getTrackedCommandBuffer(VkCommandBuffer commandBuffer)
    {
        const uint32_t currentVersion = version.load(std::memory_order_acquire);
        if (TrackedCommandBuffer* const* ppTracked = recentCommandBuffers.find(commandBuffer, currentVersion))
            return **ppTracked;

        TrackedCommandBuffer* pTracked = callBeforeThreadExit<&lookUpCommandBuffer, TrackedCommandBuffer*, VkCommandBuffer>(commandBuffer);
        recentCommandBuffers.add(commandBuffer, currentVersion, pTracked);
        return *pTracked;
    }
} // namespace vkBasalt
