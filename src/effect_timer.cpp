#include "effect_timer.hpp"

#include <algorithm>

namespace vkBasalt
{
    constexpr float NEW_TIME_WEIGHT = 0.05f;

    static uint64_t getTimestampMask(LogicalDevice* pLogicalDevice)
    {
        uint32_t count = 0;
        pLogicalDevice->vki.GetPhysicalDeviceQueueFamilyProperties(pLogicalDevice->physicalDevice, &count, nullptr);
        std::vector<VkQueueFamilyProperties> properties(count);
        pLogicalDevice->vki.GetPhysicalDeviceQueueFamilyProperties(pLogicalDevice->physicalDevice, &count, properties.data());

        const uint32_t validBits = properties[pLogicalDevice->queueFamilyIndex].timestampValidBits;
        return validBits >= 64 ? UINT64_MAX : (uint64_t(1) << validBits) - 1;
    }

    static float getMillisecondsPerTick(LogicalDevice* pLogicalDevice)
    {
        VkPhysicalDeviceProperties properties;
        pLogicalDevice->vki.GetPhysicalDeviceProperties(pLogicalDevice->physicalDevice, &properties);
        return properties.limits.timestampPeriod / 1000000.0f;
    }

    static float getAverage(const std::optional<float>& average, float newTime)
    {
        return average ? *average + (newTime - *average) * NEW_TIME_WEIGHT : newTime;
    }

    void EffectTimer::create(LogicalDevice* pLogicalDevice, uint32_t imageCount, uint32_t effectCount)
    {
        destroy(pLogicalDevice);

        timestampMask = getTimestampMask(pLogicalDevice);
        if (!timestampMask)
            return;

        millisecondsPerTick = getMillisecondsPerTick(pLogicalDevice);
        queriesPerImage     = effectCount + 1;
        wasSubmitted.assign(imageCount, false);

        VkQueryPoolCreateInfo createInfo = {};
        createInfo.sType                 = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO;
        createInfo.queryType             = VK_QUERY_TYPE_TIMESTAMP;
        createInfo.queryCount            = imageCount * queriesPerImage;
        if (pLogicalDevice->vkd.CreateQueryPool(pLogicalDevice->device, &createInfo, nullptr, &queryPool) != VK_SUCCESS)
            queryPool = VK_NULL_HANDLE;
    }

    void EffectTimer::destroy(LogicalDevice* pLogicalDevice)
    {
        pLogicalDevice->vkd.DestroyQueryPool(pLogicalDevice->device, queryPool, nullptr);
        queryPool = VK_NULL_HANDLE;
    }

    void EffectTimer::recordStart(LogicalDevice* pLogicalDevice, VkCommandBuffer commandBuffer, uint32_t imageIndex) const
    {
        if (!queryPool)
            return;

        const uint32_t firstQuery = imageIndex * queriesPerImage;
        pLogicalDevice->vkd.CmdResetQueryPool(commandBuffer, queryPool, firstQuery, queriesPerImage);

        // At the bottom of the pipe, the GPU is done with the game's frame. At the top, it could still be waiting for it.
        pLogicalDevice->vkd.CmdWriteTimestamp(commandBuffer, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, queryPool, firstQuery);
    }

    void EffectTimer::recordEffectEnd(LogicalDevice* pLogicalDevice, VkCommandBuffer commandBuffer, uint32_t imageIndex, uint32_t effectIndex) const
    {
        if (!queryPool)
            return;

        const uint32_t query = imageIndex * queriesPerImage + effectIndex + 1;
        pLogicalDevice->vkd.CmdWriteTimestamp(commandBuffer, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, queryPool, query);
    }

    void EffectTimer::update(LogicalDevice* pLogicalDevice, uint32_t imageIndex, std::vector<EffectTime>& times)
    {
        if (!queryPool)
            return;
        if (!wasSubmitted[imageIndex])
        {
            wasSubmitted[imageIndex] = true;
            return;
        }

        std::vector<uint64_t> timestamps(queriesPerImage);
        const VkResult        result = pLogicalDevice->vkd.GetQueryPoolResults(pLogicalDevice->device,
                                                                        queryPool,
                                                                        imageIndex * queriesPerImage,
                                                                        queriesPerImage,
                                                                        timestamps.size() * sizeof(uint64_t),
                                                                        timestamps.data(),
                                                                        sizeof(uint64_t),
                                                                        VK_QUERY_RESULT_64_BIT);
        if (result != VK_SUCCESS)
            return;

        const size_t effectCount = std::min<size_t>(times.size(), queriesPerImage - 1);
        for (size_t i = 0; i < effectCount; i++)
        {
            const uint64_t ticks     = (timestamps[i + 1] - timestamps[i]) & timestampMask;
            times[i].gpuMilliseconds = getAverage(times[i].gpuMilliseconds, ticks * millisecondsPerTick);
        }
    }
} // namespace vkBasalt
