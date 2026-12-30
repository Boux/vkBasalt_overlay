#pragma once

#include "gpu.hpp"

#include <string>
#include <vector>

class Swapchain
{
public:
    Swapchain(const Gpu& gpu, const std::string& formatName, vk::Extent2D extent);

    void replace(vk::Extent2D newExtent);

    uint32_t acquire(vk::Semaphore available);
    void     present(uint32_t index);

    vk::Semaphore getFinished(uint32_t index) const { return finished[index]; }
    vk::Image     getImage(uint32_t index) const { return images[index]; }
    vk::ImageView getView(uint32_t index) const { return views[index]; }

    vk::Format   format;
    vk::Extent2D extent;

private:
    const Gpu&                       gpu;
    vk::raii::SurfaceKHR             surface;
    vk::raii::SwapchainKHR           swapchain = nullptr;
    std::vector<vk::Image>           images;
    std::vector<vk::raii::ImageView> views;
    std::vector<vk::raii::Semaphore> finished;
};
