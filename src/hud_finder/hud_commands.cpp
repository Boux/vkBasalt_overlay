#include "hud_finder/hud_commands.hpp"

#include "format.hpp"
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

        bool isFullScreen(uint32_t vertices, bool hasDepth)
        {
            // Some Unreal games draw the finished picture as a grid. Objects in the world can have as many vertices, but they need depth.
            constexpr uint32_t UNREAL_GRID = 32 * 20 * 6;
            return vertices == 3 || vertices == 4 || vertices == 6 || (vertices == UNREAL_GRID && !hasDepth);
        }
    } // namespace

    void HudCommands::begin(VkCommandBuffer commandBuffer, LogicalDevice* pLogicalDevice, const VkCommandBufferBeginInfo& beginInfo)
    {
        *this                = {};
        this->commandBuffer  = commandBuffer;
        this->pLogicalDevice = pLogicalDevice;

        HudFinder* pFinder = pLogicalDevice->hudFinder.get();
        if (!pFinder || !pFinder->isActive())
            return;

        isTracked    = true;
        screenExtent = pFinder->getScreenExtent();
        pCopy        = pFinder->getCopy();

        // Only the primary command buffer knows the image
        isWatching = beginInfo.flags & VK_COMMAND_BUFFER_USAGE_RENDER_PASS_CONTINUE_BIT;
        hasDepth   = isWatching;
        if (!isWatching)
            panels.begin(commandBuffer, pFinder->getPanelFinder(), pFinder->getKnownPanels());
    }

    void HudCommands::beginRendering(const VkRenderingInfo& info)
    {
        if (!isTracked)
            return;

        beginPass(readPass(info));
        if (!(info.flags & VK_RENDERING_RESUMING_BIT))
            panels.prepareQueries();
        canCopy    = canCopyTarget() && !(info.flags & VK_RENDERING_SUSPENDING_BIT);
        canSplit   = canCopy && restarted.set(info);
        usesCanvas = canContinueCanvas();
    }

    void HudCommands::beginRenderPass(const VkRenderPassBeginInfo& beginInfo, VkSubpassContents contents)
    {
        if (!isTracked)
            return;

        subpasses   = frameRecorder.objects.getPasses(beginInfo);
        subpass     = 0;
        canContinue = pCopy && restarted.set(beginInfo, subpasses.size(), frameRecorder.objects.findContinuation(beginInfo.renderPass));
        beginSubpass(contents);
        panels.prepareQueries();
    }

    void HudCommands::beginSubpass(VkSubpassContents contents)
    {
        beginPass(subpasses[subpass]);
        canCopy  = canCopyTarget() && (canContinue || subpass + 1 == subpasses.size());
        canSplit = canCopy && canContinue && contents == VK_SUBPASS_CONTENTS_INLINE;
    }

    void HudCommands::nextSubpass(VkSubpassContents contents)
    {
        if (subpass + 1 >= subpasses.size())
            return;

        // Unity puts the last draw of the world and the HUD in one render pass. The copy has to be made outside of it.
        const bool needsCopy = canCopyAfterCover() || canCopyAfterHud();
        if (needsCopy)
            restarted.end(pLogicalDevice->vkd, commandBuffer);
        endPass();
        if (needsCopy)
            restarted.begin(pLogicalDevice->vkd, commandBuffer);

        subpass++;
        restarted.nextSubpass();
        beginSubpass(contents);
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
                if (canBePicture(colorTarget.image))
                    addHistory(colorTarget.image, false, 0);
            }
            return;
        }

        target     = newPass.colorTargets.front();
        isWatching = canBePicture(target.image) && !target.mipLevel;
        if (!isWatching)
            return;

        hasDepth        = newPass.depthTarget.has_value();
        beforePass      = histories.find(target.image);
        pass            = {};
        pass.image      = target.image;
        pass.isCovered  = target.loadOp != VK_ATTACHMENT_LOAD_OP_LOAD;
        pass.canHaveHud = !pass.isCovered;
        panels.beginPass(*target.image, !pass.isCovered);
    }

    void HudCommands::endPass()
    {
        isInPass = false;
        if (!isWatching)
            return;

        isWatching = false;
        panels.endPass();
        if (canCopyAfterCover())
            copy(AFTER_COVER);
        if (canCopyAfterHud())
            copy(AFTER_HUD);

        histories.add(pass);
        if (canBePicture(target.resolveImage))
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
        panels.add(secondary.panels);
    }

    void HudCommands::transfer(VkImage destination)
    {
        if (!isTracked)
            return;

        // TODO make a copy after this too, like AFTER_COVER. Without it, the HUD gets the effects if it starts in the next command buffer
        const std::shared_ptr<const RecordedImage> image = frameRecorder.objects.findImage(destination);
        if (canBePicture(image))
            addHistory(image, true, COVERED_BY_TRANSFER);
    }

    void HudCommands::clearImage(VkImage image)
    {
        if (!isTracked)
            return;

        const std::shared_ptr<const RecordedImage> clearedImage = frameRecorder.objects.findImage(image);
        if (canBePicture(clearedImage))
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
        panels.beginDraw();
    }

    bool HudCommands::addDraw(DrawState& state, uint32_t vertices)
    {
        const DrawKind kind = getDrawKind(state, vertices);
        if (kind == DrawKind::Nothing)
            return false;

        // Nothing changes for most draws of the world, and there can be thousands
        if (kind == DrawKind::Other && pass.isCovered && !pass.canHaveHud && !pass.hudDraws)
            return false;

        if (!addToPanels(kind, state))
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
        return isFullScreen(vertices, hasDepth) ? DrawKind::Cover : DrawKind::Other;
    }

    bool HudCommands::addToPanels(DrawKind kind, DrawState& state)
    {
        if (kind != DrawKind::Cover)
        {
            panels.addOther(kind == DrawKind::Hud ? HudImageEvent::Kind::Blended : HudImageEvent::Kind::Start);
            return kind == DrawKind::Hud;
        }

        const size_t shader = state.getTraits().fragmentShader;
        panels.addCover(shader, !openScopes && !outerScopes);
        return panels.isPanel(shader);
    }

    void HudCommands::addHistory(const std::shared_ptr<const RecordedImage>& image, bool canHaveHud, size_t coverShader)
    {
        ImageHistory history;
        history.image       = image;
        history.isCovered   = true;
        history.canHaveHud  = canHaveHud;
        history.coverShader = coverShader;
        histories.add(history);
        panels.add(*image, canHaveHud ? HudImageEvent::Kind::Cover : HudImageEvent::Kind::Start);
    }

    bool HudCommands::canBePicture(const std::shared_ptr<const RecordedImage>& image) const
    {
        if (!image || image->extent.width != screenExtent.width || image->extent.height != screenExtent.height)
            return false;

        // Shadows can look like a HUD: they're drawn on top of something that covers the whole image
        return hasAllColors(image->format);
    }

    bool HudCommands::canCopyTarget() const
    {
        return isWatching && pCopy && pCopy->spot.isIn(*target.image) && target.image->canBeCopied;
    }

    bool HudCommands::canCopyBeforeHud() const
    {
        if (!canSplit || openScopes)
            return false;

        const ImageHistory& history = pass.isCovered ? pass : beforePass;
        if (!history.canHaveHud || history.hudDraws || history.coverShader != pCopy->spot.coverShader)
            return false;

        // The pass only has to be split if that starts the canvas
        if (histories.isCopiedWithoutHud(history) && (usesCanvas || !canDrawOnCanvas()))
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
        pCopy->record(commandBuffer, target, place);
        pass.copies[place] = histories.addCopy(place);
    }

    bool HudCommands::canContinueCanvas() const
    {
        if (!canSplit || outerScopes || pass.isCovered || !canDrawOnCanvas())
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
        usesCanvas = !outerScopes && canDrawOnCanvas();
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
