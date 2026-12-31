#include "depth_finder/depth_commands.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

#include "depth_finder/depth_finder.hpp"
#include "format.hpp"
#include "frame_recorder/frame_recorder.hpp"
#include "thread_exit.hpp"

namespace vkBasalt
{
    namespace
    {
        // For draws where only the GPU knows it
        constexpr uint32_t TYPICAL_VERTICES = 1000;

        // The stencil part of an image can have a different layout
        VkImageAspectFlags getLayoutAspects(VkFormat format, VkImageLayout layout)
        {
            const bool isDepthLayout = layout == VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL || layout == VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_OPTIMAL;
            return isStencilFormat(format) && !isDepthLayout ? VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT : VK_IMAGE_ASPECT_DEPTH_BIT;
        }

        bool isWholeImage(const VkClearRect& rect, const VkExtent2D& extent)
        {
            return !rect.rect.offset.x && !rect.rect.offset.y && rect.rect.extent.width >= extent.width && rect.rect.extent.height >= extent.height;
        }
    } // namespace

    void DepthCommands::begin(VkCommandBuffer commandBuffer, LogicalDevice* pLogicalDevice, const VkCommandBufferBeginInfo& beginInfo)
    {
        *this                = {};
        this->commandBuffer  = commandBuffer;
        this->pLogicalDevice = pLogicalDevice;

        const DepthFinder* pFinder = pLogicalDevice->depthFinder.get();
        if (!pFinder || !pFinder->isActive())
            return;

        isTracked    = true;
        screenExtent = pFinder->getScreenExtent();
        task         = pFinder->getTask();

        // Only the primary command buffer knows the image
        isCounting = beginInfo.flags & VK_COMMAND_BUFFER_USAGE_RENDER_PASS_CONTINUE_BIT;
    }

    void DepthCommands::beginRendering(const VkRenderingInfo& info)
    {
        if (!isTracked || !info.pDepthAttachment || !info.pDepthAttachment->imageView)
            return;

        beginPass(frameRecorder.objects.getTarget(*info.pDepthAttachment));
        pass.isCleared &= !(info.flags & VK_RENDERING_RESUMING_BIT);
        isSuspended = info.flags & VK_RENDERING_SUSPENDING_BIT;

        const VkRenderingAttachmentInfo* pStencil = info.pStencilAttachment;
        if (pStencil && pStencil->imageView && pStencil->imageLayout != info.pDepthAttachment->imageLayout)
            layoutAspects = VK_IMAGE_ASPECT_DEPTH_BIT;
        canSplit = canCopyTarget() && restarted.set(info);
    }

    void DepthCommands::beginRenderPass(const VkRenderPassBeginInfo& beginInfo, VkSubpassContents contents)
    {
        if (!isTracked)
            return;

        subpasses        = frameRecorder.objects.getPasses(beginInfo);
        subpass          = 0;
        const auto first = std::find_if(subpasses.begin(), subpasses.end(), [](const RecordedPass& pass) { return pass.depthTarget.has_value(); });
        if (first == subpasses.end())
            return;

        beginPass(*first->depthTarget);
        isCounting &= first == subpasses.begin();
        canContinue = canCopyTarget() && restarted.set(beginInfo, subpasses.size(), frameRecorder.objects.findContinuation(beginInfo.renderPass));
        canSplit    = canContinue && contents == VK_SUBPASS_CONTENTS_INLINE;
    }

    void DepthCommands::nextSubpass(VkSubpassContents contents)
    {
        if (!hasTarget || subpass + 1 >= subpasses.size())
            return;

        const std::optional<RecordedTarget>& depthTarget = subpasses[++subpass].depthTarget;
        isCounting                                       = depthTarget && depthTarget->image == target.image;
        canSplit                                         = canContinue && contents == VK_SUBPASS_CONTENTS_INLINE;
        restarted.nextSubpass();
    }

    void DepthCommands::beginPass(const RecordedTarget& newTarget)
    {
        if (!newTarget.image || newTarget.mipLevel || !canHaveWorld(*newTarget.image))
            return;

        hasTarget     = true;
        isCounting    = true;
        isSuspended   = false;
        canSplit      = false;
        openScopes    = 0;
        target        = newTarget;
        layoutAspects = getLayoutAspects(target.image->format, target.finalLayout);

        pass           = {};
        pass.image     = target.image;
        pass.canBeRead = DepthCopy::canRead(target);
        pass.isCleared = target.loadOp == VK_ATTACHMENT_LOAD_OP_CLEAR || target.loadOp == VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        if (target.loadOp == VK_ATTACHMENT_LOAD_OP_CLEAR)
            pass.clearDepth = target.clearValue.depthStencil.depth;
    }

    void DepthCommands::endPass()
    {
        if (!std::exchange(hasTarget, false))
            return;

        isCounting = false;
        if (!pass.work && !pass.isCleared)
            return;

        const std::optional<DepthCopyPlace> place = getCopyPlace();
        if (place && !isSuspended)
            copy(*place);
        passes.push_back(std::move(pass));
    }

    std::optional<DepthCopyPlace> DepthCommands::getCopyPlace() const
    {
        if (!pass.work || !task.pCopy || !task.pCopy->fits(target))
            return std::nullopt;
        if (std::find(task.imageIds.begin(), task.imageIds.end(), pass.image->id) == task.imageIds.end())
            return std::nullopt;

        uint64_t work        = pass.work;
        bool     isFromStart = pass.isCleared;
        for (auto it = passes.rbegin(); it != passes.rend() && !isFromStart; ++it)
        {
            if (it->image != pass.image)
                continue;
            work += it->work;
            isFromStart = it->isCleared;
        }
        if (isFromStart && work < task.minWork)
            return std::nullopt;
        return isFromStart ? FROM_START : FROM_MIDDLE;
    }

    void DepthCommands::copy(DepthCopyPlace place)
    {
        task.pCopy->record(commandBuffer, target, layoutAspects, place);
        pass.copyPlace = place;
    }

    // Games that draw the weapon of the player on top of everything clear the depth before that, often in the same pass
    void DepthCommands::finishBeforeClear()
    {
        const std::optional<DepthCopyPlace> place = getCopyPlace();
        if (place && canSplit && !openScopes)
        {
            restarted.end(pLogicalDevice->vkd, commandBuffer);
            copy(*place);
            restarted.begin(pLogicalDevice->vkd, commandBuffer);
        }
        passes.push_back(pass);
        pass.copyPlace = std::nullopt;
    }

    void DepthCommands::executeCommands(const DepthCommands& secondary)
    {
        if (!isTracked || !secondary.isTracked)
            return;

        if (secondary.isCounting)
        {
            pass.work += isCounting ? secondary.pass.work : 0;
            return;
        }

        for (DepthPass later : secondary.passes)
        {
            if (secondary.task.pCopy != task.pCopy)
                later.copyPlace = std::nullopt;
            passes.push_back(std::move(later));
        }
    }

    void DepthCommands::clearImage(VkImage image, const VkClearDepthStencilValue& value, uint32_t rangeCount, const VkImageSubresourceRange* pRanges)
    {
        if (!isTracked || std::none_of(pRanges, pRanges + rangeCount, [](const auto& range) { return range.aspectMask & VK_IMAGE_ASPECT_DEPTH_BIT; }))
            return;

        const std::shared_ptr<const RecordedImage> clearedImage = frameRecorder.objects.findImage(image);
        if (clearedImage && canHaveWorld(*clearedImage))
            passes.push_back({clearedImage, true, value.depth, 0, std::nullopt});
    }

    void DepthCommands::beginScope()
    {
        openScopes += hasTarget;
    }

    void DepthCommands::endScope()
    {
        if (hasTarget && openScopes)
            openScopes--;
    }

    void DepthCommands::draw(DrawState& state, uint32_t vertices)
    {
        if (isCounting && state.writesDepth())
            pass.work += vertices ? vertices : TYPICAL_VERTICES;
    }

    void DepthCommands::clearAttachments(uint32_t count, const VkClearAttachment* pAttachments, uint32_t rectCount, const VkClearRect* pRects)
    {
        if (!isCounting || !pass.image || !rectCount || !isWholeImage(pRects[0], pass.image->extent))
            return;

        const VkClearAttachment* pEnd   = pAttachments + count;
        const VkClearAttachment* pDepth = std::find_if(pAttachments, pEnd, [](const auto& clear) { return clear.aspectMask & VK_IMAGE_ASPECT_DEPTH_BIT; });
        if (pDepth == pEnd)
            return;

        if (pass.work)
            callBeforeThreadExit<+[](DepthCommands* pCommands) { pCommands->finishBeforeClear(); }, void, DepthCommands*>(this);
        pass.isCleared  = true;
        pass.clearDepth = pDepth->clearValue.depthStencil.depth;
        pass.work       = 0;
    }

    // Upscalers draw the world with as little as a third of the screen's width, and supersampling with twice of it. Shadow
    // maps have another shape.
    bool DepthCommands::canHaveWorld(const RecordedImage& image) const
    {
        if (!screenExtent.width || !screenExtent.height)
            return false;

        const float width  = (float) image.extent.width / screenExtent.width;
        const float height = (float) image.extent.height / screenExtent.height;
        return width > 0.3f && width < 2.1f && std::abs(width / height - 1) < 0.05f;
    }
} // namespace vkBasalt
