#include "hud_finder/hud_commands.hpp"

#include <algorithm>

#include "frame_recorder/frame_recorder.hpp"
#include "hud_finder/hud_finder.hpp"
#include "hud_finder/recent_lookups.hpp"
#include "thread_exit.hpp"

namespace vkBasalt
{
    namespace
    {
        constinit thread_local RecentLookups<VkPipeline, PipelineTraits, 64> recentPipelines = {};

        PipelineTraits VKAPI_CALL lookUpPipeline(VkPipeline pipeline)
        {
            const std::shared_ptr<const RecordedPipeline> pPipeline = frameRecorder.objects.findPipeline(pipeline);
            if (!pPipeline)
                return {};

            constexpr VkColorComponentFlags RGB = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT;

            PipelineTraits traits;
            traits.fragmentShader = pPipeline->fragmentShader;
            traits.isOpaque       = pPipeline->blend && !pPipeline->blend->blendEnable;
            traits.drawsColor     = !pPipeline->blend || (pPipeline->blend->colorWriteMask & RGB);
            traits.depthTest      = pPipeline->depthTest;
            traits.depthWrite     = pPipeline->depthWrite;
            traits.stencilTest    = pPipeline->stencilTest;
            if (pPipeline->stencilOps)
                traits.canDrawAgain = std::all_of(pPipeline->stencilOps->begin(), pPipeline->stencilOps->end(), [](const VkStencilOpState& state) {
                    return vkBasalt::canDrawAgain(state.failOp, state.passOp, state.depthFailOp, state.compareOp);
                });
            return traits;
        }

        PipelineTraits getPipelineTraits(VkPipeline pipeline)
        {
            const uint32_t version = frameRecorder.objects.getPipelineVersion();
            if (const PipelineTraits* pTraits = recentPipelines.find(pipeline, version))
                return *pTraits;

            const PipelineTraits traits = callBeforeThreadExit<&lookUpPipeline, PipelineTraits, VkPipeline>(pipeline);
            recentPipelines.add(pipeline, version, traits);
            return traits;
        }

        RecordedPass readPass(const VkRenderingInfo& info)
        {
            RecordedPass pass;
            for (uint32_t i = 0; i < info.colorAttachmentCount; i++)
            {
                if (info.pColorAttachments[i].imageView)
                    pass.colorTargets.push_back(frameRecorder.objects.getTarget(info.pColorAttachments[i]));
            }
            if (info.pDepthAttachment && info.pDepthAttachment->imageView)
                pass.depthTarget = frameRecorder.objects.getTarget(*info.pDepthAttachment);
            return pass;
        }

        VkImageLayout getLayout(const VkRenderingInfo& info)
        {
            for (uint32_t i = 0; i < info.colorAttachmentCount; i++)
            {
                if (info.pColorAttachments[i].imageView)
                    return info.pColorAttachments[i].imageLayout;
            }
            return VK_IMAGE_LAYOUT_UNDEFINED;
        }
    } // namespace

    void HudCommands::begin(VkCommandBuffer commandBuffer, LogicalDevice* pLogicalDevice, const VkCommandBufferBeginInfo& beginInfo)
    {
        *this                = {};
        this->commandBuffer  = commandBuffer;
        this->pLogicalDevice = pLogicalDevice;

        const HudFinder* pFinder = pLogicalDevice->hudFinder.get();
        if (!pFinder || !pFinder->isActive())
            return;

        isTracked    = true;
        screenExtent = pFinder->getScreenExtent();
        pCopy        = pFinder->getCopy();

        // Only the primary command buffer knows the image
        isWatching = beginInfo.flags & VK_COMMAND_BUFFER_USAGE_RENDER_PASS_CONTINUE_BIT;
        hasDepth   = isWatching;
    }

    void HudCommands::beginRendering(const VkRenderingInfo& info)
    {
        if (!isTracked)
            return;

        beginPass(readPass(info));
        layout  = getLayout(info);
        canCopy = isWatching && pCopy && pCopy->spot.isIn(*target.image) && target.image->canBeCopied
                  && !(info.flags & VK_RENDERING_SUSPENDING_BIT);
        canSplit   = canCopy && restarted.set(info);
        usesCanvas = canContinueCanvas();
    }

    void HudCommands::beginRenderPass(const VkRenderPassBeginInfo& beginInfo)
    {
        if (!isTracked)
            return;

        // TODO make the copy here too, so far that only works with vkCmdBeginRendering
        subpasses = frameRecorder.objects.getPasses(beginInfo);
        subpass   = 0;
        beginPass(subpasses.front());
    }

    void HudCommands::nextSubpass()
    {
        if (subpass + 1 >= subpasses.size())
            return;

        endPass();
        beginPass(subpasses[++subpass]);
    }

    void HudCommands::beginPass(const RecordedPass& newPass)
    {
        isWatching = false;
        canCopy    = false;
        canSplit   = false;
        openScopes = 0;
        usesCanvas = false;
        isInPass   = true;

        if (newPass.colorTargets.size() != 1)
        {
            for (const RecordedTarget& colorTarget : newPass.colorTargets)
            {
                if (isScreenSized(colorTarget.image))
                    addHistory(colorTarget.image, false, 0);
            }
            return;
        }

        target     = newPass.colorTargets.front();
        isWatching = isScreenSized(target.image) && !target.mipLevel;
        if (!isWatching)
            return;

        hasDepth        = newPass.depthTarget.has_value();
        beforePass      = histories.find(target.image);
        pass            = {};
        pass.image      = target.image;
        pass.isCovered  = target.loadOp != VK_ATTACHMENT_LOAD_OP_LOAD;
        pass.canHaveHud = !pass.isCovered;
    }

    void HudCommands::endPass()
    {
        isInPass = false;
        if (!isWatching)
            return;

        isWatching = false;
        if (canCopyAfterCover())
            copy(AFTER_COVER);
        if (canCopyAfterHud())
            copy(AFTER_HUD);

        histories.add(pass);
        if (isScreenSized(target.resolveImage))
            addHistory(target.resolveImage, true, COVERED_BY_TRANSFER);
    }

    void HudCommands::executeCommands(const HudCommands& secondary)
    {
        if (!isTracked || !secondary.isTracked)
            return;

        if (secondary.isWatching && !isWatching)
            return;

        if (secondary.isWatching)
        {
            ImageHistory later = secondary.pass;
            later.image        = pass.image;
            later.hudFormat    = target.viewFormat;
            later.hudOrder     = later.hudDraws ? histories.startHud() : 0;
            addToHistory(pass, later);
            return;
        }

        ImageHistories later = secondary.histories;
        if (secondary.pCopy != pCopy)
            later.forgetCopies();
        histories.add(later);
    }

    void HudCommands::transfer(VkImage destination)
    {
        if (!isTracked)
            return;

        // TODO make a copy after this too, like AFTER_COVER. Without it, the HUD gets the effects if it starts in the next command buffer
        const std::shared_ptr<const RecordedImage> image = frameRecorder.objects.findImage(destination);
        if (isScreenSized(image))
            addHistory(image, true, COVERED_BY_TRANSFER);
    }

    void HudCommands::clearImage(VkImage image)
    {
        if (!isTracked)
            return;

        const std::shared_ptr<const RecordedImage> clearedImage = frameRecorder.objects.findImage(image);
        if (isScreenSized(clearedImage))
            addHistory(clearedImage, false, 0);
    }

    void HudCommands::beginScope()
    {
        outerScopes += !isInPass;
        if (!isWatching)
            return;

        // The last chance if the HUD is in this scope, because the pass can't be split until it ends
        if (canSplit && !openScopes && canCopyAfterCover())
            splitPassToCopy(AFTER_COVER);
        openScopes++;
        usesCanvas = false;
    }

    void HudCommands::endScope()
    {
        if (!isInPass && outerScopes)
            outerScopes--;
        if (isWatching && openScopes)
            openScopes--;
    }

    void HudCommands::draw(uint32_t vertices)
    {
        if (!isWatching)
            return;

        const DrawKind kind = getDrawKind(vertices);
        if (kind == DrawKind::Nothing)
            return;

        if (kind != DrawKind::Hud)
        {
            pass.isCovered   = true;
            pass.canHaveHud  = kind == DrawKind::Cover;
            pass.coverShader = kind == DrawKind::Cover ? traits.fragmentShader : 0;
            pass.hudDraws    = 0;
            pass.canvasDraws = 0;
            pass.copies      = {};
            usesCanvas       = false;
            return;
        }

        if (!pass.hudDraws)
        {
            pass.hudOrder  = histories.startHud();
            pass.hudFormat = target.viewFormat;
            if (canCopyBeforeHud())
                callBeforeThreadExit<+[](HudCommands* pCommands) { pCommands->splitPassToCopy(BEFORE_HUD); }, void, HudCommands*>(this);
        }
        pass.hudDraws++;
        if (!usesCanvas || !canDrawAgain())
            return;

        pass.canvasDraws++;
        histories.addCanvasDraw();
        isDrawnAgain = true;
    }

    void HudCommands::clearAttachments(uint32_t count, const VkClearAttachment* pAttachments)
    {
        for (uint32_t i = 0; usesCanvas && i < count; i++)
            isDrawnAgain |= (pAttachments[i].aspectMask & VK_IMAGE_ASPECT_COLOR_BIT) != 0;
    }

    void HudCommands::setStencilOp(
        VkStencilFaceFlags faces, VkStencilOp failOp, VkStencilOp passOp, VkStencilOp depthFailOp, VkCompareOp compareOp)
    {
        const bool canDraw = vkBasalt::canDrawAgain(failOp, passOp, depthFailOp, compareOp);
        if (faces & VK_STENCIL_FACE_FRONT_BIT)
            canFaceDrawAgain[0] = canDraw;
        if (faces & VK_STENCIL_FACE_BACK_BIT)
            canFaceDrawAgain[1] = canDraw;
    }

    HudCommands::DrawKind HudCommands::getDrawKind(uint32_t vertices)
    {
        if (traitsPipeline != pipeline)
        {
            traits         = getPipelineTraits(pipeline);
            traitsPipeline = pipeline;
        }

        if (!traits.drawsColor)
            return DrawKind::Nothing;

        const bool isDepthTested = traits.depthTest.value_or(depthTest.value_or(false));
        const bool isDepthStored = traits.depthWrite.value_or(depthWrite.value_or(false));
        if (hasDepth && isDepthTested && isDepthStored)
            return DrawKind::Other;
        if (!traits.isOpaque)
            return DrawKind::Hud;
        return vertices == 3 || vertices == 4 || vertices == 6 ? DrawKind::Cover : DrawKind::Other;
    }

    void HudCommands::addHistory(const std::shared_ptr<const RecordedImage>& image, bool canHaveHud, size_t coverShader)
    {
        ImageHistory history;
        history.image       = image;
        history.isCovered   = true;
        history.canHaveHud  = canHaveHud;
        history.coverShader = coverShader;
        histories.add(history);
    }

    bool HudCommands::isScreenSized(const std::shared_ptr<const RecordedImage>& image) const
    {
        return image && image->extent.width == screenExtent.width && image->extent.height == screenExtent.height;
    }

    bool HudCommands::canCopyBeforeHud() const
    {
        if (!canSplit || openScopes)
            return false;

        const ImageHistory& history = pass.isCovered ? pass : beforePass;
        if (!history.canHaveHud || history.hudDraws || history.coverShader != pCopy->spot.coverShader)
            return false;

        // The pass only has to be split if that starts the canvas
        if (histories.isCopiedWithoutHud(history) && (usesCanvas || !pCopy->canDrawOnCanvas(target)))
            return false;

        // Without a cover, it can also be in another command buffer that we don't know here
        return history.isCovered || !pCopy->spot.coverShader;
    }

    bool HudCommands::canCopyAfterCover() const
    {
        return canCopy && pass.isCovered && pass.canHaveHud && !pass.hudDraws
               && pass.coverShader == pCopy->spot.coverShader && pCopy->isHudImage(*target.image);
    }

    bool HudCommands::canCopyAfterHud() const
    {
        if (!canCopy || !pCopy->hasPlace(AFTER_HUD) || !pass.hudDraws || !pCopy->isHudImage(*target.image))
            return false;
        return !pass.isCovered || pass.coverShader == pCopy->spot.coverShader;
    }

    void HudCommands::copy(HudCopyPlace place)
    {
        pCopy->record(commandBuffer, target, layout, place);
        pass.copies[place] = histories.addCopy(place);
    }

    bool HudCommands::canContinueCanvas() const
    {
        if (!canSplit || outerScopes || pass.isCovered || !pCopy->canDrawOnCanvas(target))
            return false;
        if (histories.isOnCanvas(beforePass))
            return true;

        // The cover can be in an earlier command buffer. HudFinder checks that when it knows the whole frame.
        const bool canStartElsewhere = pCopy->hasClearedCanvas() && pCopy->isHudImage(*target.image);
        return canStartElsewhere && !beforePass.isCovered && beforePass.canvasDraws == beforePass.hudDraws;
    }

    bool HudCommands::canDrawAgain() const
    {
        if (!restarted.hasStencil() || !traits.stencilTest.value_or(stencilTest.value_or(false)))
            return true;
        return traits.canDrawAgain.value_or(canFaceDrawAgain[0] && canFaceDrawAgain[1]);
    }

    void HudCommands::splitPassToCopy(HudCopyPlace place)
    {
        endRestarted();
        copy(place);
        beginRestarted(VK_NULL_HANDLE);
        usesCanvas = !outerScopes && pCopy->canDrawOnCanvas(target);
    }

    bool HudCommands::startNextPass()
    {
        const bool isDone = canvasImage == HudCanvas::IMAGE_COUNT;
        endRestarted();

        // They all draw to different images, but use the same depth and stencil image
        if (isDone || restarted.hasDepthOrStencil())
            waitForDraws();

        beginRestarted(isDone ? VK_NULL_HANDLE : pCopy->getCanvas()->getView(canvasImage));
        canvasImage  = isDone ? 0 : canvasImage + 1;
        isDrawnAgain = !isDone;
        return !isDone;
    }

    void HudCommands::waitForDraws()
    {
        constexpr VkPipelineStageFlags STAGES = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT
                                                | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;

        VkMemoryBarrier barrier = {};
        barrier.sType           = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
        barrier.srcAccessMask   = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        barrier.dstAccessMask   = barrier.srcAccessMask | VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT;
        pLogicalDevice->vkd.CmdPipelineBarrier(commandBuffer, STAGES, STAGES, 0, 1, &barrier, 0, nullptr, 0, nullptr);
    }

    void HudCommands::beginRestarted(VkImageView canvasView)
    {
        const DeviceDispatch& vkd = pLogicalDevice->vkd;
        (vkd.CmdBeginRendering ? vkd.CmdBeginRendering : vkd.CmdBeginRenderingKHR)(commandBuffer, restarted.getInfo(canvasView));
    }

    void HudCommands::endRestarted()
    {
        const DeviceDispatch& vkd = pLogicalDevice->vkd;
        (vkd.CmdEndRendering ? vkd.CmdEndRendering : vkd.CmdEndRenderingKHR)(commandBuffer);
    }
} // namespace vkBasalt
