#ifndef RESTARTED_RENDERING_HPP_INCLUDED
#define RESTARTED_RENDERING_HPP_INCLUDED

#include <array>

#include "vulkan_include.hpp"

namespace vkBasalt
{
    // Continues a pass of the game after we ended it in the middle
    class RestartedRendering
    {
    public:
        // False if the pass has something that would be lost or that we don't know
        bool set(const VkRenderingInfo& gameInfo);

        // Only valid until this object is moved or set again
        const VkRenderingInfo* getInfo();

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

        static bool setAttachment(Attachment& attachment, const VkRenderingAttachmentInfo* pGameInfo);
        static void linkExtensions(Attachment& attachment);

        VkRenderingInfo                                              info;
        VkRenderingFragmentShadingRateAttachmentInfoKHR              shadingRate;
        std::array<Attachment, MAX_COLOR_ATTACHMENTS>                colors;
        std::array<VkRenderingAttachmentInfo, MAX_COLOR_ATTACHMENTS> colorInfos;
        Attachment                                                   depth;
        Attachment                                                   stencil;
    };
} // namespace vkBasalt

#endif // RESTARTED_RENDERING_HPP_INCLUDED
