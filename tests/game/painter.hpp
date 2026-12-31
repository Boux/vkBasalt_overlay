#pragma once

#include "commands.hpp"
#include "options.hpp"
#include "passes.hpp"

#include <array>

// The same as in shaders/draw.glsl
struct Draw
{
    std::array<float, 4> rect         = {0, 0, 1, 1};  // x, y, width and height, from 0 to 1
    std::array<float, 4> color        = {1, 1, 1, 1};
    float                depth        = 0;
    float                offset       = 0;  // Moves the pattern of the world
    int32_t              pattern      = 0;  // HUD: 1 = soft edges, 2 = stripes
    int32_t              change       = 0;  // The color change, 0 = none
    int32_t              isFlipped    = 0;
    int32_t              gridVertices = 0;  // Covers the rectangle with more than two triangles
};

class Painter
{
public:
    Painter(const Gpu& gpu, const Options& options, vk::Format swapchainFormat);

    vk::raii::DescriptorSet makeTexture(vk::ImageView view) const;

    void beginPass(Commands& commands, const PassTarget& color, vk::AttachmentLoadOp loadOp, vk::ImageView depth = nullptr) const;
    void startHudSubpass(Commands& commands, vk::Extent2D extent) const;
    void endPass(Commands& commands) const { passes.end(commands); }
    void draw(const Commands& commands, vk::Pipeline pipeline, const Draw& draw, vk::DescriptorSet texture = nullptr) const;
    void clearDepth(const Commands& commands, vk::Extent2D extent) const;
    void clearColor(const Commands& commands, vk::Rect2D area) const;

    vk::ImageLayout     getLayout(vk::Format format) const { return passes.getLayout(format); }
    vk::ImageUsageFlags getUsage(vk::Format format) const { return passes.getUsage(format); }

    // Between 0 (close) and 1 (far away), in the way that the game stores it
    float getDepth(float distance) const { return isDepthReversed ? 1 - distance : distance; }

private:
    enum class Blend
    {
        Off,
        Alpha,
        Add,
        WriteMask,  // Only the alpha channel
        ReadMask
    };

    struct PipelineTarget
    {
        vk::Format format;
        uint32_t   subpass;
        vk::Format depthFormat = vk::Format::eUndefined;
        bool       usesDepth   = false;
    };

    static void        setViewport(const Commands& commands, vk::Extent2D extent);
    vk::raii::Pipeline makePipeline(vk::ShaderModule fragment, const PipelineTarget& target, Blend blend) const;

    const Gpu&                    gpu;
    bool                          isDepthReversed;
    Passes                        passes;
    vk::raii::Sampler             sampler;
    vk::raii::DescriptorSetLayout textureLayout;
    vk::raii::DescriptorPool      descriptorPool;
    vk::raii::PipelineLayout      layout;
    vk::raii::ShaderModule        vertexShader;
    vk::raii::ShaderModule        worldShader;
    vk::raii::ShaderModule        copyShader;
    vk::raii::ShaderModule        hudShader;
    PipelineTarget                worldTarget;
    PipelineTarget                imageTarget;
    PipelineTarget                screenTarget;
    PipelineTarget                hudCoverTarget;  // The copy of the world in the pass of the HUD
    PipelineTarget                hudTarget;
    PipelineTarget                shadowTarget;

public:
    static constexpr vk::Format COLOR_FORMAT     = vk::Format::eR8G8B8A8Unorm;
    static constexpr vk::Format SHADOW_FORMAT    = vk::Format::eR8Unorm;
    static constexpr vk::Format DEPTH_FORMAT     = Passes::DEPTH_FORMAT;
    static constexpr vk::Format HUD_DEPTH_FORMAT = Passes::HUD_DEPTH_FORMAT;

    const vk::raii::Pipeline sky;
    const vk::raii::Pipeline box;
    const vk::raii::Pipeline copy;
    const vk::raii::Pipeline hud;
    const vk::raii::Pipeline panel;
    const vk::raii::Pipeline glow;
    const vk::raii::Pipeline mask;
    const vk::raii::Pipeline masked;
    const vk::raii::Pipeline changeColors;
    const vk::raii::Pipeline copyToScreen;
    const vk::raii::Pipeline drawOnScreen;
    const vk::raii::Pipeline light;
    const vk::raii::Pipeline shadow;
};
