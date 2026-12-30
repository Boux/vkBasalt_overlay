#ifndef EFFECT_TIMER_HPP_INCLUDED
#define EFFECT_TIMER_HPP_INCLUDED
#include <optional>
#include <string>
#include <vector>

#include "vulkan_include.hpp"

#include "logical_device.hpp"

namespace vkBasalt
{
    struct EffectTime
    {
        std::string          effectName;
        float                loadMilliseconds = 0.0f;
        std::optional<float> gpuMilliseconds;  // Average of the last frames, empty until the GPU measured it
    };

    // Measures how long the GPU works on each effect of a swapchain
    class EffectTimer
    {
    public:
        // The GPU has to be done with the effects
        void create(LogicalDevice* pLogicalDevice, uint32_t imageCount, uint32_t effectCount);
        void destroy(LogicalDevice* pLogicalDevice);

        void recordStart(LogicalDevice* pLogicalDevice, VkCommandBuffer commandBuffer, uint32_t imageIndex) const;
        void recordEffectEnd(LogicalDevice* pLogicalDevice, VkCommandBuffer commandBuffer, uint32_t imageIndex, uint32_t effectIndex) const;

        // Call before submitting the effects for this image. Reads what the GPU measured the last time, without waiting for it.
        void update(LogicalDevice* pLogicalDevice, uint32_t imageIndex, std::vector<EffectTime>& times);

    private:
        VkQueryPool       queryPool           = VK_NULL_HANDLE;
        uint32_t          queriesPerImage     = 0;
        uint64_t          timestampMask       = 0;
        float             millisecondsPerTick = 0.0f;
        std::vector<bool> wasSubmitted;  // For each image, queries can't be read before the GPU used them
    };
} // namespace vkBasalt

#endif // EFFECT_TIMER_HPP_INCLUDED
