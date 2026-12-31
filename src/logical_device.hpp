#ifndef LOGICAL_DEVICE_HPP_INCLUDED
#define LOGICAL_DEVICE_HPP_INCLUDED
#include <vector>
#include <fstream>
#include <string>
#include <iostream>
#include <vector>
#include <memory>
#include <mutex>

#include "vulkan_include.hpp"
#include "vkdispatch.hpp"

namespace vkBasalt
{
    struct OverlayPersistentState;  // Forward declaration
    class ImGuiOverlay;  // Forward declaration
    class HudFinder;  // Forward declaration
    class DepthFinder;  // Forward declaration

    struct LogicalDevice
    {
        DeviceDispatch           vkd;
        InstanceDispatch         vki;
        VkDevice                 device;
        VkPhysicalDevice         physicalDevice;
        VkInstance               instance;
        VkQueue                  queue;
        std::mutex               queueLock;  // see lockQueue
        uint32_t                 queueFamilyIndex;
        VkCommandPool            commandPool;
        bool                     supportsMutableFormat;
        bool                     supportsPreciseQueries;
        bool                     supportsCompute;  // Whether effects can use compute shaders
        bool                     supportsStorageWithoutFormat;

        // Persistent overlay state that survives swapchain recreation
        std::unique_ptr<OverlayPersistentState> overlayPersistentState;

        // ImGui overlay - lives at device level to survive swapchain recreation
        std::unique_ptr<ImGuiOverlay> imguiOverlay;

        // Null if the frame recorder is off
        std::unique_ptr<HudFinder> hudFinder;

        // Null if depth capture is off
        std::unique_ptr<DepthFinder> depthFinder;
    };

    // Null for devices that were created without vkBasalt
    LogicalDevice* findDeviceByKey(void* key);

    // Every Vulkan object that has functions starts with a pointer that's the same for its whole device
    template<typename DispatchableType>
    LogicalDevice* findDevice(DispatchableType object)
    {
        return findDeviceByKey(*(void**) object);
    }
} // namespace vkBasalt

#endif // LOGICAL_DEVICE_HPP_INCLUDED
