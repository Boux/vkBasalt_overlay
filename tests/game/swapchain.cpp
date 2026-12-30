#include "swapchain.hpp"

#include <algorithm>
#include <map>
#include <stdexcept>

namespace
{
    const std::map<std::string, vk::Format> FORMATS = {
        {"unorm", vk::Format::eB8G8R8A8Unorm},
        {"srgb", vk::Format::eB8G8R8A8Srgb},
    };

    uint32_t getImageCount(const Gpu& gpu, vk::SurfaceKHR surface)
    {
        return std::max(3u, gpu.physicalDevice.getSurfaceCapabilitiesKHR(surface).minImageCount);
    }
} // namespace

Swapchain::Swapchain(const Gpu& gpu, const std::string& formatName, vk::Extent2D extent)
    : format(FORMATS.at(formatName)), extent(extent), gpu(gpu), surface(gpu.instance, vk::HeadlessSurfaceCreateInfoEXT{})
{
    if (!gpu.physicalDevice.getSurfaceSupportKHR(gpu.queueFamily, surface))
        throw std::runtime_error("the GPU can't present without a window");
    replace(extent);
}

void Swapchain::replace(vk::Extent2D newExtent)
{
    gpu.device.waitIdle();
    views.clear();
    finished.clear();

    extent = newExtent;
    const vk::SwapchainCreateInfoKHR createInfo = {.surface          = surface,
                                                   .minImageCount    = getImageCount(gpu, surface),
                                                   .imageFormat      = format,
                                                   .imageColorSpace  = vk::ColorSpaceKHR::eSrgbNonlinear,
                                                   .imageExtent      = extent,
                                                   .imageArrayLayers = 1,
                                                   .imageUsage       = vk::ImageUsageFlagBits::eColorAttachment,
                                                   .preTransform     = vk::SurfaceTransformFlagBitsKHR::eIdentity,
                                                   .compositeAlpha   = vk::CompositeAlphaFlagBitsKHR::eOpaque,
                                                   .presentMode      = vk::PresentModeKHR::eFifo,
                                                   .clipped          = true,
                                                   .oldSwapchain     = swapchain};
    swapchain = vk::raii::SwapchainKHR(gpu.device, createInfo);
    images    = swapchain.getImages();
    for (const vk::Image image : images)
    {
        views.push_back(createView(gpu, image, format));
        finished.emplace_back(gpu.device, vk::SemaphoreCreateInfo{});
    }
}

uint32_t Swapchain::acquire(vk::Semaphore available)
{
    return swapchain.acquireNextImage(UINT64_MAX, available).value;
}

void Swapchain::present(uint32_t index)
{
    const vk::Semaphore    wait   = finished[index];
    const vk::SwapchainKHR handle = swapchain;
    (void) gpu.queue.presentKHR(
        {.waitSemaphoreCount = 1, .pWaitSemaphores = &wait, .swapchainCount = 1, .pSwapchains = &handle, .pImageIndices = &index});
}
