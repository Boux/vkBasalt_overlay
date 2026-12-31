#ifndef RESTARTED_RENDERING_HPP_INCLUDED
#define RESTARTED_RENDERING_HPP_INCLUDED

#include <array>
#include <vector>

#include "vkdispatch.hpp"
#include "vulkan_include.hpp"

namespace vkBasalt
{
    // Changes an attachment for a render pass that continues another one. Returns false if something would be lost
    bool continueAttachment(VkAttachmentDescription& attachment);
    bool continueAttachment(VkAttachmentDescription2& attachment);

    // Continues a pass of the game after we ended it in the middle
    class RestartedRendering
    {
    public:
        // False if the pass has something that would be lost or that we don't know
        bool set(const VkRenderingInfo& gameInfo);
        bool set(const VkRenderPassBeginInfo& gameInfo, uint32_t newSubpassCount, VkRenderPass continuation);
        void nextSubpass() { subpass++; }  // When the game goes to the next one

        // Only for a subpass that the game doesn't fill with secondary command buffers, unless it's already finished.
        // With a canvas, the pass draws to that instead of the game's image.
        void begin(const DeviceDispatch& vkd, VkCommandBuffer commandBuffer, VkImageView canvas = VK_NULL_HANDLE);
        void end(const DeviceDispatch& vkd, VkCommandBuffer commandBuffer) const;

        // TODO render passes need framebuffers with the canvas
        bool canUseCanvas() const { return !renderPass.renderPass; }
        bool hasDepthOrStencil() const { return depth.info.imageView || stencil.info.imageView; }
        bool hasStencil() const { return stencil.info.imageView; }

    private:
        static constexpr uint32_t MAX_COLOR_ATTACHMENTS = 8;

        struct Attachment
        {
            VkRenderingAttachmentInfo info;
#ifdef VK_KHR_maintenance10
            VkRenderingAttachmentFlagsInfoKHR flags;
#endif
#ifdef VK_KHR_unified_image_layouts
            VkAttachmentFeedbackLoopInfoEXT feedbackLoop;
#endif
        };

        // Only valid until this object is moved, set again, or this is called again
        const VkRenderingInfo*       getInfo(VkImageView canvas);
        const VkRenderPassBeginInfo* getRenderPassInfo();

        static bool setAttachment(Attachment& attachment, const VkRenderingAttachmentInfo* pGameInfo);
        static void linkExtensions(Attachment& attachment);
        static void replaceImage(VkRenderingAttachmentInfo& info, VkImageView canvas);

        VkRenderingInfo                                              info;
        VkRenderingFragmentShadingRateAttachmentInfoKHR              shadingRate;
        std::array<Attachment, MAX_COLOR_ATTACHMENTS>                colors;
        std::array<VkRenderingAttachmentInfo, MAX_COLOR_ATTACHMENTS> colorInfos;
        Attachment                                                   depth;
        Attachment                                                   stencil;

        VkRenderPassBeginInfo           renderPass     = {};  // Without a handle if the game uses vkCmdBeginRendering
        VkRenderPassAttachmentBeginInfo attachmentInfo = {};
        std::vector<VkImageView>        attachmentViews;  // Only if the framebuffer doesn't have them
        uint32_t                        subpassCount = 1;
        uint32_t                        subpass      = 0;  // The current one
    };
} // namespace vkBasalt

#endif // RESTARTED_RENDERING_HPP_INCLUDED
