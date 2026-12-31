#pragma once

#include "commands.hpp"

#include <map>
#include <string>
#include <tuple>

// Where a pass draws to
struct PassTarget
{
    vk::ImageView view;
    vk::Format    format;
    vk::Extent2D  extent;
};

// Begins and ends passes. DXVK uses vkCmdBeginRendering ("dynamic"), but many games that are made for Vulkan have render
// pass objects:
// - objects: the oldest way
// - imageless: with newer functions, and framebuffers that only get their images when a pass begins
// - subpasses: with an empty subpass before the one that draws
class Passes
{
public:
    Passes(const Gpu& gpu, const std::string& kind, vk::Format swapchainFormat);

    void begin(const Commands& commands, const PassTarget& color, vk::AttachmentLoadOp loadOp, vk::ImageView depth, float clearDepth) const;
    void end(const Commands& commands) const;

    vk::ImageLayout     getLayout(vk::Format format) const;  // What a color image has before and after a pass
    vk::ImageUsageFlags getUsage(vk::Format format) const;

    // For the pipelines
    vk::RenderPass getRenderPass(vk::Format format, vk::AttachmentLoadOp loadOp, bool hasDepth) const;  // Null without objects
    uint32_t       getSubpass() const { return subpassCount - 1; }

    static constexpr vk::Format DEPTH_FORMAT = vk::Format::eD32Sfloat;

private:
    using RenderPassKey  = std::tuple<vk::Format, vk::AttachmentLoadOp, bool>;
    using FramebufferKey = std::pair<vk::ImageView, vk::ImageView>;

    void                  beginObject(const Commands& commands, const PassTarget& color, vk::RenderPass renderPass, vk::ImageView depth, float clearDepth) const;
    vk::Framebuffer       getFramebuffer(const PassTarget& color, vk::RenderPass renderPass, vk::ImageView depth) const;
    vk::raii::Framebuffer makeFramebuffer(const PassTarget& color, vk::RenderPass renderPass, vk::ImageView depth) const;

    const Gpu&       gpu;
    const bool       usesObjects;
    const bool       isImageless;
    const uint32_t   subpassCount;
    const vk::Format swapchainFormat;

    mutable std::map<RenderPassKey, vk::raii::RenderPass>   renderPasses;
    mutable std::map<FramebufferKey, vk::raii::Framebuffer> framebuffers;
};
