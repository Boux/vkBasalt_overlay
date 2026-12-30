#include "hud_finder/hud_commands.hpp"

#include "frame_recorder/frame_recorder.hpp"
#include "hud_finder/hud_finder.hpp"
#include "thread_exit.hpp"

namespace vkBasalt
{
    namespace
    {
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
        isOnCanvas = false;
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
        {
            copy(SMALL_AFTER_HUD);
            if (pCopy->needsFullCopy())
                copy(AFTER_HUD);
        }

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
        returnToGame();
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

    void HudCommands::draw(DrawState& state, uint32_t vertices)
    {
        if (!isWatching)
            return;

        isDrawnAgain = addDraw(state, vertices);
        if (!isDrawnAgain)
            returnToGame();
    }

    bool HudCommands::addDraw(DrawState& state, uint32_t vertices)
    {
        const DrawKind kind = getDrawKind(state, vertices);
        if (kind == DrawKind::Nothing)
            return false;

        if (kind != DrawKind::Hud)
        {
            pass.isCovered   = true;
            pass.canHaveHud  = kind == DrawKind::Cover;
            pass.coverShader = kind == DrawKind::Cover ? state.getTraits().fragmentShader : 0;
            pass.hudDraws    = 0;
            pass.canvasDraws = 0;
            pass.copies      = {};
            usesCanvas       = false;
            return false;
        }

        if (!pass.hudDraws)
        {
            pass.hudOrder  = histories.startHud();
            pass.hudFormat = target.viewFormat;
            if (canCopyBeforeHud())
                callBeforeThreadExit<+[](HudCommands* pCommands) { pCommands->splitPassToCopy(BEFORE_HUD); }, void, HudCommands*>(this);
        }
        pass.hudDraws++;
        if (!usesCanvas || (restarted.hasStencil() && !state.canDrawStencilAgain()))
            return false;

        pass.canvasDraws++;
        histories.addCanvasDraw();
        return true;
    }

    void HudCommands::clearAttachments(uint32_t count, const VkClearAttachment* pAttachments)
    {
        // DepthCommands can split the game's pass before a clear
        returnToGame();
        for (uint32_t i = 0; usesCanvas && i < count; i++)
            isDrawnAgain |= (pAttachments[i].aspectMask & VK_IMAGE_ASPECT_COLOR_BIT) != 0;
    }

    HudCommands::DrawKind HudCommands::getDrawKind(DrawState& state, uint32_t vertices)
    {
        if (!state.getTraits().drawsColor)
            return DrawKind::Nothing;
        if (hasDepth && state.writesDepth())
            return DrawKind::Other;
        if (!state.getTraits().isOpaque)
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

    void HudCommands::splitPassToCopy(HudCopyPlace place)
    {
        restarted.end(pLogicalDevice->vkd, commandBuffer);
        copy(place);
        restarted.begin(pLogicalDevice->vkd, commandBuffer);
        isOnCanvas = false;
        usesCanvas = !outerScopes && pCopy->canDrawOnCanvas(target);
    }

    bool HudCommands::startNextPass()
    {
        if (repeats == HudCanvas::IMAGE_COUNT)
        {
            repeats      = 0;
            isDrawnAgain = false;
            isOnCanvas   = !isOnCanvas;
            return false;
        }

        repeats++;
        const uint32_t image = isOnCanvas ? HudCanvas::IMAGE_COUNT - repeats : repeats;  // 0 is the game's
        restarted.end(pLogicalDevice->vkd, commandBuffer);

        // Once per draw is enough for the images, but they all use the same depth and stencil image
        if (repeats == 1 || restarted.hasDepthOrStencil())
            waitForDraws();

        restarted.begin(pLogicalDevice->vkd, commandBuffer, image ? pCopy->getCanvas()->getView(image - 1) : VK_NULL_HANDLE);
        return true;
    }

    void HudCommands::returnToGame()
    {
        if (!isOnCanvas)
            return;

        isOnCanvas = false;
        restarted.end(pLogicalDevice->vkd, commandBuffer);
        waitForDraws();
        restarted.begin(pLogicalDevice->vkd, commandBuffer);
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
} // namespace vkBasalt
