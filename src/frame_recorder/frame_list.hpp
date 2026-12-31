#ifndef FRAME_LIST_HPP_INCLUDED
#define FRAME_LIST_HPP_INCLUDED

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "vulkan_include.hpp"

namespace vkBasalt
{
    struct RecordedImage
    {
        uint32_t   id;
        VkExtent2D extent;
        VkFormat   format;
        bool       isSwapchain;
        VkImage    handle;  // The game can destroy it before the list is shown
        bool       canBeCopied;
        bool       isMultisampled;
    };

    // Empty values are set while drawing, or unknown
    struct RecordedPipeline
    {
        uint32_t                                           id             = 0;
        size_t                                             fragmentShader = 0;
        std::optional<VkPipelineColorBlendAttachmentState> blend;
        std::optional<bool>                                depthTest;
        std::optional<bool>                                depthWrite;
        std::optional<bool>                                stencilTest;
        std::optional<std::array<VkStencilOpState, 2>>     stencilOps;  // Front, back
    };

    // Draws in a row that use the same pipeline and depth settings
    struct RecordedDraws
    {
        std::shared_ptr<const RecordedPipeline> pipeline;
        std::optional<bool>                     depthTest;
        std::optional<bool>                     depthWrite;
        uint32_t                                count       = 0;
        uint32_t                                minVertices = UINT32_MAX;
        uint32_t                                maxVertices = 0;  // 0 if only the GPU knows
    };

    struct RecordedTarget
    {
        std::shared_ptr<const RecordedImage> image;
        VkFormat                             viewFormat = VK_FORMAT_UNDEFINED;
        VkAttachmentLoadOp                   loadOp     = VK_ATTACHMENT_LOAD_OP_LOAD;
        std::shared_ptr<const RecordedImage> resolveImage;
        uint32_t                             mipLevel   = 0;
        uint32_t                             arrayLayer = 0;
        VkImageLayout                        finalLayout = VK_IMAGE_LAYOUT_UNDEFINED;  // Right after the pass
        VkClearValue                         clearValue  = {};
        VkImageView                          view        = VK_NULL_HANDLE;  // Only for vkCmdBeginRendering
    };

    struct RecordedPass
    {
        std::vector<RecordedTarget>   colorTargets;
        std::optional<RecordedTarget> depthTarget;
        bool                          isContinuation = false;  // Started in another command buffer
        bool                          isNextSubpass  = false;  // In the same render pass as the one before
        std::vector<RecordedDraws>    draws;
    };

    struct RecordedTransfer
    {
        const char*                          name;
        std::shared_ptr<const RecordedImage> source;
        std::shared_ptr<const RecordedImage> destination;
    };

    struct RecordedDispatches
    {
        uint32_t count;
    };

    using FrameEvent = std::variant<RecordedPass, RecordedTransfer, RecordedDispatches>;

    struct RecordedFrame
    {
        std::vector<FrameEvent> events;
        uint32_t                unknownCommandBuffers = 0;  // Filled by the game before the recording started
    };

    struct FrameList
    {
        VkExtent2D                 swapchainExtent;
        VkFormat                   swapchainFormat;
        std::vector<RecordedFrame> frames;
        std::string                path;
    };

    // True if the pass draws to an image that's at least half as wide and high as the swapchain
    bool isScreenSized(const RecordedPass& pass, VkExtent2D swapchainExtent);

    std::string describe(const RecordedImage& image);
    std::string describe(const FrameEvent& event);
    std::string describe(const RecordedDraws& draws);

    // Returns the path of the new file, or an empty string if it can't be written
    std::string writeFrameList(const FrameList& frameList);
} // namespace vkBasalt

#endif // FRAME_LIST_HPP_INCLUDED
