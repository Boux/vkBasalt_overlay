#pragma once

#include "commands.hpp"
#include "options.hpp"

#include <algorithm>
#include <map>
#include <string>
#include <tuple>

// Where a pass draws to
struct PassTarget
{
    vk::ImageView view;
    vk::Format    format;
    vk::Extent2D  extent;
    bool          isHud = false;  // This pass draws the HUD
};

// Begins and ends passes. DXVK uses vkCmdBeginRendering ("dynamic"), but many games that are made for Vulkan have render
// pass objects:
// - objects: the oldest way
// - imageless: with newer functions, and framebuffers that only get their images when a pass begins
// - subpasses: with an empty subpass before the one that draws, and one more if the HUD has its own
class Passes
{
public:
    Passes(const Gpu& gpu, const Options& options, vk::Format swapchainFormat);

    void begin(Commands& commands, const PassTarget& color, vk::AttachmentLoadOp loadOp, vk::ImageView depth, float clearDepth) const;
    void startHudSubpass(Commands& commands) const;
    void end(Commands& commands) const;

    vk::ImageLayout     getLayout(vk::Format format) const;  // What a color image has before and after a pass
    vk::ImageUsageFlags getUsage(vk::Format format) const;

    // For the pipelines
    vk::RenderPass getRenderPass(vk::Format format, vk::AttachmentLoadOp loadOp, vk::Format depthFormat) const;  // Null without objects
    uint32_t       getFirstSubpass() const { return std::min(subpassCount - 1, 1u); }
    uint32_t       getHudSubpass() const { return subpassCount - 1; }

    static constexpr vk::Format DEPTH_FORMAT     = vk::Format::eD32Sfloat;
    static constexpr vk::Format HUD_DEPTH_FORMAT = vk::Format::eD32SfloatS8Uint;  // Not kept after the pass

private:
    using RenderPassKey  = std::tuple<vk::Format, vk::AttachmentLoadOp, vk::Format>;
    using FramebufferKey = std::pair<vk::ImageView, vk::ImageView>;

    void                  beginObject(Commands& commands, const PassTarget& color, vk::RenderPass renderPass, vk::ImageView depth, float clearDepth) const;
    void                  goToSubpass(Commands& commands, uint32_t newSubpass) const;
    vk::SubpassContents   getContents(uint32_t subpass) const;
    vk::Framebuffer       getFramebuffer(const PassTarget& color, vk::RenderPass renderPass, vk::ImageView depth) const;
    vk::raii::Framebuffer makeFramebuffer(const PassTarget& color, vk::RenderPass renderPass, vk::ImageView depth) const;

    const Gpu&       gpu;
    const bool       usesObjects;
    const bool       isImageless;
    const bool       hasJobs;
    const uint32_t   subpassCount;
    const vk::Format swapchainFormat;

    mutable std::map<RenderPassKey, vk::raii::RenderPass>   renderPasses;
    mutable std::map<FramebufferKey, vk::raii::Framebuffer> framebuffers;

    // The current pass
    mutable vk::CommandBufferInheritanceInfo job;
    mutable bool                             isHud = false;
};
