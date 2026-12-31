#include "hud_finder/restarted_rendering.hpp"

#include "format.hpp"

namespace vkBasalt
{
    namespace
    {
        constexpr VkRenderingFlags KNOWN_FLAGS = VK_RENDERING_ENABLE_LEGACY_DITHERING_BIT_EXT
#ifdef VK_KHR_maintenance10
                                                 | VK_RENDERING_LOCAL_READ_CONCURRENT_ACCESS_CONTROL_BIT_KHR
#endif
            ;

        // Without these, what's drawn before the restart is lost
        bool isKept(VkAttachmentStoreOp storeOp)
        {
            return storeOp == VK_ATTACHMENT_STORE_OP_STORE || storeOp == VK_ATTACHMENT_STORE_OP_NONE;
        }

        VkAttachmentLoadOp getNextLoadOp(VkAttachmentLoadOp loadOp)
        {
            return loadOp == VK_ATTACHMENT_LOAD_OP_CLEAR || loadOp == VK_ATTACHMENT_LOAD_OP_DONT_CARE ? VK_ATTACHMENT_LOAD_OP_LOAD : loadOp;
        }

        template<typename Attachment>
        bool continueAnyAttachment(Attachment& attachment)
        {
            if (!isKept(attachment.storeOp) || (isStencilFormat(attachment.format) && !isKept(attachment.stencilStoreOp)))
                return false;

            attachment.loadOp        = getNextLoadOp(attachment.loadOp);
            attachment.stencilLoadOp = getNextLoadOp(attachment.stencilLoadOp);
            attachment.initialLayout = attachment.finalLayout;
            return true;
        }
    } // namespace

    bool continueAttachment(VkAttachmentDescription& attachment)
    {
        return continueAnyAttachment(attachment);
    }

    bool continueAttachment(VkAttachmentDescription2& attachment)
    {
        return !attachment.pNext && continueAnyAttachment(attachment);
    }

    bool RestartedRendering::set(const VkRenderingInfo& gameInfo)
    {
        if ((gameInfo.flags & ~KNOWN_FLAGS) || gameInfo.viewMask || gameInfo.colorAttachmentCount > MAX_COLOR_ATTACHMENTS)
            return false;

        renderPass  = {};
        info        = gameInfo;
        shadingRate = {};
        for (auto* pNext = (const VkBaseInStructure*) gameInfo.pNext; pNext; pNext = pNext->pNext)
        {
            if (pNext->sType != VK_STRUCTURE_TYPE_RENDERING_FRAGMENT_SHADING_RATE_ATTACHMENT_INFO_KHR)
                return false;
            shadingRate = *(const VkRenderingFragmentShadingRateAttachmentInfoKHR*) pNext;
        }

        for (uint32_t i = 0; i < gameInfo.colorAttachmentCount; i++)
        {
            if (!setAttachment(colors[i], &gameInfo.pColorAttachments[i]))
                return false;
        }
        return setAttachment(depth, gameInfo.pDepthAttachment) && setAttachment(stencil, gameInfo.pStencilAttachment);
    }

    bool RestartedRendering::set(const VkRenderPassBeginInfo& gameInfo, uint32_t newSubpassCount, VkRenderPass continuation)
    {
        if (!continuation)
            return false;

        subpassCount               = newSubpassCount;
        subpass                    = 0;
        renderPass                 = gameInfo;
        renderPass.renderPass      = continuation;
        renderPass.clearValueCount = 0;
        renderPass.pClearValues    = nullptr;
        attachmentInfo             = {};
        for (auto* pNext = (const VkBaseInStructure*) gameInfo.pNext; pNext; pNext = pNext->pNext)
        {
            if (pNext->sType != VK_STRUCTURE_TYPE_RENDER_PASS_ATTACHMENT_BEGIN_INFO)
                return false;
            attachmentInfo = *(const VkRenderPassAttachmentBeginInfo*) pNext;
            attachmentViews.assign(attachmentInfo.pAttachments, attachmentInfo.pAttachments + attachmentInfo.attachmentCount);
        }
        return true;
    }

    void RestartedRendering::begin(const DeviceDispatch& vkd, VkCommandBuffer commandBuffer, VkImageView canvas)
    {
        if (renderPass.renderPass)
        {
            vkd.CmdBeginRenderPass(commandBuffer, getRenderPassInfo(), VK_SUBPASS_CONTENTS_INLINE);
            for (uint32_t i = 0; i < subpass; i++)
                vkd.CmdNextSubpass(commandBuffer, VK_SUBPASS_CONTENTS_INLINE);
            return;
        }
        (vkd.CmdBeginRendering ? vkd.CmdBeginRendering : vkd.CmdBeginRenderingKHR)(commandBuffer, getInfo(canvas));
    }

    void RestartedRendering::end(const DeviceDispatch& vkd, VkCommandBuffer commandBuffer) const
    {
        if (renderPass.renderPass)
        {
            // Vulkan only allows this in the last subpass
            for (uint32_t i = subpass + 1; i < subpassCount; i++)
                vkd.CmdNextSubpass(commandBuffer, VK_SUBPASS_CONTENTS_INLINE);
            vkd.CmdEndRenderPass(commandBuffer);
            return;
        }
        (vkd.CmdEndRendering ? vkd.CmdEndRendering : vkd.CmdEndRenderingKHR)(commandBuffer);
    }

    const VkRenderingInfo* RestartedRendering::getInfo(VkImageView canvas)
    {
        shadingRate.pNext = nullptr;
        info.pNext        = shadingRate.sType ? &shadingRate : nullptr;

        for (uint32_t i = 0; i < info.colorAttachmentCount; i++)
        {
            linkExtensions(colors[i]);
            colorInfos[i] = colors[i].info;
            if (canvas && colorInfos[i].imageView)
                replaceImage(colorInfos[i], canvas);
        }
        linkExtensions(depth);
        linkExtensions(stencil);

        info.pColorAttachments  = colorInfos.data();
        info.pDepthAttachment   = info.pDepthAttachment ? &depth.info : nullptr;
        info.pStencilAttachment = info.pStencilAttachment ? &stencil.info : nullptr;
        return &info;
    }

    const VkRenderPassBeginInfo* RestartedRendering::getRenderPassInfo()
    {
        attachmentInfo.pNext        = nullptr;
        attachmentInfo.pAttachments = attachmentViews.data();
        renderPass.pNext            = attachmentInfo.sType ? &attachmentInfo : nullptr;
        return &renderPass;
    }

    bool RestartedRendering::setAttachment(Attachment& attachment, const VkRenderingAttachmentInfo* pGameInfo)
    {
        attachment = {};
        if (!pGameInfo)
            return true;

        attachment.info = *pGameInfo;
        if (!pGameInfo->imageView)
        {
            attachment.info.pNext = nullptr;
            return true;
        }
        if (!isKept(pGameInfo->storeOp) || pGameInfo->resolveMode)
            return false;

        attachment.info.loadOp = getNextLoadOp(pGameInfo->loadOp);

        for (auto* pNext = (const VkBaseInStructure*) pGameInfo->pNext; pNext; pNext = pNext->pNext)
        {
            switch (pNext->sType)
            {
#ifdef VK_KHR_maintenance10
                case VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_FLAGS_INFO_KHR:
                    attachment.flags = *(const VkRenderingAttachmentFlagsInfoKHR*) pNext;
                    break;
#endif
#ifdef VK_KHR_unified_image_layouts
                case VK_STRUCTURE_TYPE_ATTACHMENT_FEEDBACK_LOOP_INFO_EXT:
                    attachment.feedbackLoop = *(const VkAttachmentFeedbackLoopInfoEXT*) pNext;
                    break;
#endif
                default: return false;
            }
        }
        return true;
    }

    void RestartedRendering::replaceImage(VkRenderingAttachmentInfo& info, VkImageView canvas)
    {
        info             = {};
        info.sType       = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
        info.imageView   = canvas;
        info.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        info.loadOp      = VK_ATTACHMENT_LOAD_OP_LOAD;
        info.storeOp     = VK_ATTACHMENT_STORE_OP_STORE;
    }

    void RestartedRendering::linkExtensions(Attachment& attachment)
    {
        attachment.info.pNext = nullptr;
#ifdef VK_KHR_maintenance10
        if (attachment.flags.sType)
        {
            attachment.flags.pNext = attachment.info.pNext;
            attachment.info.pNext  = &attachment.flags;
        }
#endif
#ifdef VK_KHR_unified_image_layouts
        if (attachment.feedbackLoop.sType)
        {
            attachment.feedbackLoop.pNext = attachment.info.pNext;
            attachment.info.pNext         = &attachment.feedbackLoop;
        }
#endif
    }
} // namespace vkBasalt
