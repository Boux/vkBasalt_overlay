#ifndef COLOR_CURVE_BUFFER_HPP_INCLUDED
#define COLOR_CURVE_BUFFER_HPP_INCLUDED

#include <vector>

#include "hud_finder/color_change.hpp"
#include "logical_device.hpp"
#include "vulkan_include.hpp"

namespace vkBasalt
{
    // Gives a ColorCurve to the shaders that include color_curve.h. There's one for each swapchain image, because the GPU can
    // still be busy with the last frame.
    class ColorCurveBuffer
    {
    public:
        // Throws if there's not enough memory
        ColorCurveBuffer(LogicalDevice* pLogicalDevice, uint32_t imageCount);
        ColorCurveBuffer(const ColorCurveBuffer&) = delete;
        ~ColorCurveBuffer();

        void write(uint32_t imageIndex, const ColorCurve& curve) { pCurves[imageIndex] = curve; }

        VkDescriptorSetLayout  getLayout() const { return layout; }
        const VkDescriptorSet& getDescriptorSet(uint32_t imageIndex) const { return descriptorSets[imageIndex]; }

    private:
        void destroy();

        LogicalDevice*               pLogicalDevice;
        VkBuffer                     buffer  = VK_NULL_HANDLE;
        VkDeviceMemory               memory  = VK_NULL_HANDLE;
        ColorCurve*                  pCurves = nullptr;
        VkDescriptorSetLayout        layout  = VK_NULL_HANDLE;
        VkDescriptorPool             pool    = VK_NULL_HANDLE;
        std::vector<VkDescriptorSet> descriptorSets;
    };
} // namespace vkBasalt

#endif // COLOR_CURVE_BUFFER_HPP_INCLUDED
