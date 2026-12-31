#include "gpu.hpp"

#include <algorithm>
#include <ranges>
#include <stdexcept>

namespace
{
    // The headless surface makes the tests independent of windows and compositors
    vk::raii::Instance createInstance(const vk::raii::Context& context)
    {
        constexpr const char*     extensions[] = {vk::KHRSurfaceExtensionName, vk::EXTHeadlessSurfaceExtensionName};
        const vk::ApplicationInfo application{.pApplicationName = "vkBasalt test game", .apiVersion = vk::ApiVersion13};
        return {context, vk::InstanceCreateInfo{.pApplicationInfo = &application, .enabledExtensionCount = 2, .ppEnabledExtensionNames = extensions}};
    }

    uint32_t findQueueFamily(const vk::raii::PhysicalDevice& physicalDevice)
    {
        const auto families = physicalDevice.getQueueFamilyProperties();
        const auto canDraw  = [](const auto& family) { return bool(family.queueFlags & vk::QueueFlagBits::eGraphics); };
        const auto found    = std::ranges::find_if(families, canDraw);
        if (found == families.end())
            throw std::runtime_error("the GPU can't draw");
        return found - families.begin();
    }

    vk::raii::Device createDevice(const vk::raii::PhysicalDevice& physicalDevice, uint32_t queueFamily)
    {
        constexpr float                          priority  = 1.0f;
        constexpr const char*                    extension = vk::KHRSwapchainExtensionName;
        const vk::DeviceQueueCreateInfo          queue     = {.queueFamilyIndex = queueFamily, .queueCount = 1, .pQueuePriorities = &priority};
        vk::PhysicalDeviceVulkan12Features       imageless = {.imagelessFramebuffer = true};
        const vk::PhysicalDeviceVulkan13Features features  = {
             .pNext = &imageless, .shaderDemoteToHelperInvocation = true, .synchronization2 = true, .dynamicRendering = true};
        const vk::DeviceCreateInfo createInfo = {.pNext                   = &features,
                                                 .queueCreateInfoCount    = 1,
                                                 .pQueueCreateInfos       = &queue,
                                                 .enabledExtensionCount   = 1,
                                                 .ppEnabledExtensionNames = &extension};
        return {physicalDevice, createInfo};
    }

    uint32_t findMemoryType(const Gpu& gpu, uint32_t allowedTypes)
    {
        const auto properties = gpu.physicalDevice.getMemoryProperties();
        const auto isUsable   = [&](uint32_t type) {
            return (allowedTypes >> type & 1) && (properties.memoryTypes[type].propertyFlags & vk::MemoryPropertyFlagBits::eDeviceLocal);
        };
        const auto types = std::views::iota(0u, properties.memoryTypeCount);
        const auto found = std::ranges::find_if(types, isUsable);
        if (found == types.end())
            throw std::runtime_error("no memory for an image");
        return *found;
    }
} // namespace

Gpu::Gpu()
    : instance(createInstance(context)),
      physicalDevice(vk::raii::PhysicalDevices(instance).front()),
      queueFamily(findQueueFamily(physicalDevice)),
      device(createDevice(physicalDevice, queueFamily)),
      queue(device, queueFamily, 0)
{
}

Image::Image(const Gpu& gpu, vk::Format format, vk::Extent2D extent, vk::ImageUsageFlags usage) : format(format)
{
    image = {gpu.device,
             vk::ImageCreateInfo{.imageType   = vk::ImageType::e2D,
                                 .format      = format,
                                 .extent      = {extent.width, extent.height, 1},
                                 .mipLevels   = 1,
                                 .arrayLayers = 1,
                                 .usage       = usage}};

    const auto requirements = image.getMemoryRequirements();
    const auto memoryType   = findMemoryType(gpu, requirements.memoryTypeBits);
    memory                  = {gpu.device, vk::MemoryAllocateInfo{.allocationSize = requirements.size, .memoryTypeIndex = memoryType}};
    image.bindMemory(memory, 0);
    view = createView(gpu, image, format);
}

vk::ImageAspectFlags getAspects(vk::Format format)
{
    using enum vk::ImageAspectFlagBits;
    if (format == vk::Format::eD32SfloatS8Uint)
        return eDepth | eStencil;
    return format == vk::Format::eD32Sfloat ? eDepth : eColor;
}

vk::raii::ImageView createView(const Gpu& gpu, vk::Image image, vk::Format format)
{
    return {gpu.device,
            vk::ImageViewCreateInfo{
                .image = image, .viewType = vk::ImageViewType::e2D, .format = format, .subresourceRange = {getAspects(format), 0, 1, 0, 1}}};
}
