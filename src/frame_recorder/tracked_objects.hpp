#ifndef TRACKED_OBJECTS_HPP_INCLUDED
#define TRACKED_OBJECTS_HPP_INCLUDED

#include <atomic>
#include <memory>
#include <mutex>
#include <optional>
#include <unordered_map>
#include <vector>

#include "frame_recorder/frame_list.hpp"
#include "vulkan_include.hpp"

namespace vkBasalt
{
    struct TrackedView
    {
        std::shared_ptr<const RecordedImage> image;
        VkFormat                             format     = VK_FORMAT_UNDEFINED;
        uint32_t                             mipLevel   = 0;
        uint32_t                             arrayLayer = 0;
    };

    struct TrackedSubpass
    {
        std::vector<uint32_t> colorAttachments;
        std::vector<uint32_t> resolveAttachments;
        uint32_t              depthAttachment = VK_ATTACHMENT_UNUSED;
    };

    struct TrackedRenderPass
    {
        std::vector<VkAttachmentLoadOp> loadOps;
        std::vector<VkImageLayout>      finalLayouts;
        std::vector<TrackedSubpass>     subpasses;

        // The same pass, but it keeps what was drawn before. Null if this one can't be ended in the middle
        VkRenderPass continuation = VK_NULL_HANDLE;
    };

    // Remembers what the game's Vulkan objects were created with
    class TrackedObjects
    {
    public:
        void addImage(VkImage image, const VkImageCreateInfo& createInfo);
        void addSwapchainImage(VkImage image, VkExtent2D extent, VkFormat format);
        void removeImage(VkImage image);
        void addView(VkImageView view, const VkImageViewCreateInfo& createInfo);
        void removeView(VkImageView view);
        void addFramebuffer(VkFramebuffer framebuffer, const VkFramebufferCreateInfo& createInfo);
        void removeFramebuffer(VkFramebuffer framebuffer);
        void addRenderPass(VkRenderPass renderPass, TrackedRenderPass trackedRenderPass);
        VkRenderPass removeRenderPass(VkRenderPass renderPass);  // Returns the continuation, which has to be destroyed too
        void addShader(VkShaderModule shader, const VkShaderModuleCreateInfo& createInfo);
        void removeShader(VkShaderModule shader);
        void addPipeline(VkPipeline pipeline, const VkGraphicsPipelineCreateInfo& createInfo);
        void removePipeline(VkPipeline pipeline);

        std::shared_ptr<const RecordedImage>    findImage(VkImage image);
        std::shared_ptr<const RecordedPipeline> findPipeline(VkPipeline pipeline);
        VkRenderPass                            findContinuation(VkRenderPass renderPass);
        uint32_t                                getPipelineVersion() const { return pipelineVersion; }  // Changes when one is destroyed
        RecordedTarget                          getTarget(const VkRenderingAttachmentInfo& attachment);
        std::vector<RecordedPass>               getPasses(const VkRenderPassBeginInfo& beginInfo);  // One for each subpass

    private:
        TrackedView      findView(VkImageView view);
        RecordedPass     getPass(const TrackedRenderPass&        renderPass,
                                 uint32_t                        subpass,
                                 const std::vector<TrackedView>& attachments,
                                 const VkRenderPassBeginInfo&    beginInfo);
        RecordedPipeline readPipeline(const VkGraphicsPipelineCreateInfo& createInfo);
        size_t           hashShader(const VkPipelineShaderStageCreateInfo& stage);
        bool             hasColorAttachments(const VkGraphicsPipelineCreateInfo& createInfo);

        std::mutex mutex;
        uint32_t   nextImageId    = 1;
        uint32_t   nextPipelineId = 1;

        std::atomic<uint32_t> pipelineVersion = 1;

        std::unordered_map<VkImage, std::shared_ptr<const RecordedImage>>       images;
        std::unordered_map<VkImageView, TrackedView>                            views;
        std::unordered_map<VkFramebuffer, std::vector<TrackedView>>             framebuffers;
        std::unordered_map<VkRenderPass, TrackedRenderPass>                     renderPasses;
        std::unordered_map<VkShaderModule, size_t>                              shaders;
        std::unordered_map<VkPipeline, std::shared_ptr<const RecordedPipeline>> pipelines;
    };
} // namespace vkBasalt

#endif // TRACKED_OBJECTS_HPP_INCLUDED
