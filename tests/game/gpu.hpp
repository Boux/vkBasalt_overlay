#pragma once

#include <vulkan/vulkan_raii.hpp>

struct Gpu
{
    Gpu();

    vk::raii::Context        context;
    vk::raii::Instance       instance;
    vk::raii::PhysicalDevice physicalDevice;
    uint32_t                 queueFamily;
    vk::raii::Device         device;
    vk::raii::Queue          queue;
};

struct Image
{
    Image(const Gpu& gpu, vk::Format format, vk::Extent2D extent, vk::ImageUsageFlags usage);

    vk::Format             format;
    vk::raii::DeviceMemory memory = nullptr;
    vk::raii::Image        image  = nullptr;
    vk::raii::ImageView    view   = nullptr;
};

bool                isDepthFormat(vk::Format format);
vk::raii::ImageView createView(const Gpu& gpu, vk::Image image, vk::Format format);
