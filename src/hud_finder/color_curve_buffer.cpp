#include "hud_finder/color_curve_buffer.hpp"

#include "buffer.hpp"
#include "descriptor_set.hpp"
#include "util.hpp"

namespace vkBasalt
{
    // Vulkan allows devices to need offsets in steps of up to 256 bytes
    static_assert(sizeof(ColorCurve) % 256 == 0);

    ColorCurveBuffer::ColorCurveBuffer(LogicalDevice* pLogicalDevice, uint32_t imageCount) : pLogicalDevice(pLogicalDevice)
    {
        try
        {
            createBuffer(pLogicalDevice,
                         sizeof(ColorCurve) * imageCount,
                         VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                         VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                         buffer,
                         memory);
            throwIfFailed(pLogicalDevice->vkd.MapMemory(pLogicalDevice->device, memory, 0, VK_WHOLE_SIZE, 0, (void**) &pCurves), "map buffer memory");
        }
        catch (...)
        {
            destroy();
            throw;
        }

        layout = createUniformBufferDescriptorSetLayout(pLogicalDevice);
        pool   = createDescriptorPool(pLogicalDevice, {{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, imageCount}});
        for (uint32_t i = 0; i < imageCount; i++)
            descriptorSets.push_back(writeBufferDescriptorSet(pLogicalDevice, pool, layout, buffer, sizeof(ColorCurve) * i, sizeof(ColorCurve)));
    }

    ColorCurveBuffer::~ColorCurveBuffer()
    {
        destroy();
    }

    void ColorCurveBuffer::destroy()
    {
        pLogicalDevice->vkd.DestroyDescriptorPool(pLogicalDevice->device, pool, nullptr);
        pLogicalDevice->vkd.DestroyDescriptorSetLayout(pLogicalDevice->device, layout, nullptr);
        pLogicalDevice->vkd.DestroyBuffer(pLogicalDevice->device, buffer, nullptr);
        pLogicalDevice->vkd.FreeMemory(pLogicalDevice->device, memory, nullptr);
    }
} // namespace vkBasalt
