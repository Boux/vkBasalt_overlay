#ifndef RESTARTED_RENDERING_HPP_INCLUDED
#define RESTARTED_RENDERING_HPP_INCLUDED

#include <array>

#include "vkdispatch.hpp"
#include "vulkan_include.hpp"

namespace vkBasalt
{
    // Continues a pass of the game after we ended it in the middle
    class RestartedRendering
    {
    public:
        // False if the pass has something that would be lost or that we don't know
        bool set(const VkRenderingInfo& gameInfo);

        // With a canvas, the pass draws to that instead of the game's image
        void begin(const DeviceDispatch& vkd, VkCommandBuffer commandBuffer, VkImageView canvas = VK_NULL_HANDLE);
        void end(const DeviceDispatch& vkd, VkCommandBuffer commandBuffer) const;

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
        const VkRenderingInfo* getInfo(VkImageView canvas);

        static bool setAttachment(Attachment& attachment, const VkRenderingAttachmentInfo* pGameInfo);
        static void linkExtensions(Attachment& attachment);
        static void replaceImage(VkRenderingAttachmentInfo& info, VkImageView canvas);

        VkRenderingInfo                                              info;
        VkRenderingFragmentShadingRateAttachmentInfoKHR              shadingRate;
        std::array<Attachment, MAX_COLOR_ATTACHMENTS>                colors;
        std::array<VkRenderingAttachmentInfo, MAX_COLOR_ATTACHMENTS> colorInfos;
        Attachment                                                   depth;
        Attachment                                                   stencil;
    };
} // namespace vkBasalt

#endif // RESTARTED_RENDERING_HPP_INCLUDED
