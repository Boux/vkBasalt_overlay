#ifndef GRAPHICS_PASS_HPP_INCLUDED
#define GRAPHICS_PASS_HPP_INCLUDED

#include <optional>
#include <vector>

#include "logical_device.hpp"
#include "reshade/effect_module.hpp"
#include "vulkan_include.hpp"

namespace vkBasalt
{
    // An image that a pass draws to
    struct RenderTarget
    {
        VkFormat                 format;
        std::vector<VkImageView> views;  // One for each image index
        VkImageLayout            layout;  // Before and after the pass
    };

    struct GraphicsPassInfo
    {
        const reshadefx::effect::pass& pass;
        VkExtent2D                     extent;
        std::vector<RenderTarget>      targets;
        std::optional<RenderTarget>    stencil;
        bool                           clearsStencil;
        VkShaderModule                 vertexShader;
        VkShaderModule                 pixelShader;  // Null if the pass only changes the stencil image
        const VkSpecializationInfo&    constants;
        VkPipelineLayout               pipelineLayout;
    };

    // A pass of a ReShade shader that draws something. It waits for the passes before it, and lets the ones after it wait.
    class GraphicsPass
    {
    public:
        // Throws if it fails
        GraphicsPass(LogicalDevice* pLogicalDevice, const GraphicsPassInfo& info);
        GraphicsPass(const GraphicsPass&) = delete;
        ~GraphicsPass();

        // The descriptor sets have to be bound
        void record(VkCommandBuffer commandBuffer, uint32_t imageIndex) const;

    private:
        GraphicsPass() = default;

        void createRenderPass(const GraphicsPassInfo& info);
        void createPipeline(const GraphicsPassInfo& info);

        LogicalDevice*             pLogicalDevice = nullptr;
        VkExtent2D                 extent         = {};
        uint32_t                   vertices       = 0;
        VkRenderPass               renderPass     = VK_NULL_HANDLE;
        VkPipeline                 pipeline       = VK_NULL_HANDLE;
        std::vector<VkFramebuffer> framebuffers;  // One for each image index
    };
} // namespace vkBasalt

#endif // GRAPHICS_PASS_HPP_INCLUDED
