#include "hud_finder/hud_finder.hpp"

#include <algorithm>
#include <cmath>
#include <sstream>
#include <tuple>
#include <utility>

#include "format.hpp"
#include "hud_finder/command_buffers.hpp"
#include "logger.hpp"

namespace vkBasalt
{
    namespace
    {
        using scoped_lock = std::lock_guard<std::mutex>;

        // Menus and loading screens can look different for a moment
        constexpr uint32_t FRAMES_BEFORE_CHANGE = 3;

        // Longer, because a single menu can have something that can't be drawn again
        constexpr uint32_t FRAMES_BEFORE_CANVAS_CHANGE = 120;

        // After the last color change. The first frames of a change can't be corrected, so this shouldn't be turned off and on all the time
        constexpr uint32_t FRAMES_WITH_FULL_COPY = 120;

        bool hasHud(const ImageHistory& history)
        {
            return history.canHaveHud && history.hudDraws;
        }

        // Other overlays draw to the swapchain image, so that only has the HUD if no other image does
        auto getRank(const ImageHistory& history)
        {
            return std::make_tuple(!history.image->isSwapchain, history.coverShader != 0, history.hudOrder);
        }

        std::optional<ImageHistory> findHud(const std::vector<ImageHistory>& histories)
        {
            std::optional<ImageHistory> best;
            for (const ImageHistory& history : histories)
            {
                if (hasHud(history) && (!best || getRank(history) > getRank(*best)))
                    best = history;
            }
            return best;
        }

        std::string describeCover(size_t coverShader)
        {
            if (!coverShader)
                return "something unknown";
            if (coverShader == COVERED_BY_TRANSFER)
                return "a copy";

            std::stringstream text;
            text << "shader " << std::hex << coverShader;
            return text.str();
        }

        std::string describeHud(const ImageHistory& hud)
        {
            return std::to_string(hud.hudDraws) + (hud.hudDraws == 1 ? " draw" : " draws") + " after " + describeCover(hud.coverShader) + " on "
                   + describe(*hud.image);
        }
    } // namespace

    void HudFinder::setActive(bool newActive, bool newNeedsCanvas, bool newNeedsColorChange)
    {
        scoped_lock l(mutex);
        needsCanvas      = newNeedsCanvas && pLogicalDevice->supportsMutableFormat;
        needsColorChange = newNeedsColorChange && pLogicalDevice->supportsMutableFormat;
        colorChange      = needsColorChange ? colorChange : ColorChangeState::None;
        hasFailed &= newActive;
        hasCanvasFailed &= needsCanvas;
        newActive &= !hasFailed;
        if (newActive == active)
            return;

        active = newActive;
        if (active)
            return;

        frame         = {};
        pCopy         = nullptr;
        pMaskedInput  = nullptr;
        newSpotFrames = 0;
        currentStatus = {};
        lastStatus    = {};
        hudShare      = std::nullopt;
        colorChange   = ColorChangeState::None;

        missedCanvasFrames = 0;
        framesWithFullCopy = 0;
    }

    std::shared_ptr<const HudCopy> HudFinder::getCopy() const
    {
        scoped_lock l(mutex);
        return pCopy;
    }

    VkExtent2D HudFinder::getScreenExtent() const
    {
        scoped_lock l(mutex);
        return screenExtent;
    }

    void HudFinder::submit(VkQueue queue, uint32_t count, const VkSubmitInfo* pSubmits)
    {
        // Our own work is on this queue, so the copies are only finished in time if they are too
        if (!isActive() || queue != pLogicalDevice->queue)
            return;

        scoped_lock l(mutex);
        for (const VkSubmitInfo* pSubmit = pSubmits; pSubmit != pSubmits + count; pSubmit++)
            std::for_each_n(pSubmit->pCommandBuffers, pSubmit->commandBufferCount, [&](VkCommandBuffer commandBuffer) { addToFrame(commandBuffer); });
    }

    void HudFinder::submit(VkQueue queue, uint32_t count, const VkSubmitInfo2* pSubmits)
    {
        if (!isActive() || queue != pLogicalDevice->queue)
            return;

        scoped_lock l(mutex);
        for (const VkSubmitInfo2* pSubmit = pSubmits; pSubmit != pSubmits + count; pSubmit++)
            std::for_each_n(pSubmit->pCommandBufferInfos, pSubmit->commandBufferInfoCount, [&](const auto& info) { addToFrame(info.commandBuffer); });
    }

    void HudFinder::addToFrame(VkCommandBuffer commandBuffer)
    {
        const HudCommands& commands = getTrackedCommandBuffer(commandBuffer).hudCommands;
        if (commands.getCopy() != frame.pCopy)
        {
            frame.histories.forgetCopies();
            frame.pCopy = commands.getCopy();
        }
        frame.histories.add(commands.getHistories());
        if (pCopy && commands.getCopy() == pCopy && commands.getHistories().hasCopiesWithoutHud())
            pCopy->setCanvasCleared();
    }

    FrameWithoutHud HudFinder::present(VkExtent2D swapchainExtent, VkFormat swapchainFormat, std::shared_ptr<const MaskedInput> pNewMaskedInput)
    {
        if (!isActive())
            return {};

        scoped_lock l(mutex);
        screenExtent = swapchainExtent;
        pMaskedInput = std::move(pNewMaskedInput);

        const Frame                       lastFrame = std::exchange(frame, {});
        const std::optional<ImageHistory> hud       = findHud(lastFrame.histories.getAll());

        const FrameWithoutHud result = hud ? findCopy(lastFrame, *hud) : FrameWithoutHud();
        updateStatus(hud, result);
        if (hud)
            updateCopy(*hud, result, swapchainFormat);

        framesWithFullCopy -= framesWithFullCopy > 0;
        if (pCopy)
            pCopy->setNeedsFullCopy(framesWithFullCopy > 0);
        return result;
    }

    FrameWithoutHud HudFinder::findCopy(const Frame& lastFrame, const ImageHistory& hud) const
    {
        // The swapchain can already have a new size
        const VkExtent2D& extent = hud.image->extent;
        if (!lastFrame.pCopy || extent.width != screenExtent.width || extent.height != screenExtent.height)
            return {};

        // A later copy to the same image replaces the one from before the HUD
        for (HudCopyPlace place : {BEFORE_HUD, AFTER_COVER})
        {
            if (lastFrame.histories.isLastCopy(place, hud.copies[place]))
                return {lastFrame.pCopy,
                        place,
                        lastFrame.histories.isOnCanvas(hud),
                        lastFrame.histories.isLastCopy(SMALL_AFTER_HUD, hud.copies[SMALL_AFTER_HUD]),
                        lastFrame.histories.isLastCopy(AFTER_HUD, hud.copies[AFTER_HUD])};
        }
        return {};
    }

    void HudFinder::updateCopy(const ImageHistory& hud, const FrameWithoutHud& result, VkFormat swapchainFormat)
    {
        if (!hud.image->canBeCopied)
            return;

        const HudSpot spot       = HudSpot::get(hud);
        const bool    isSameSpot = pCopy && pCopy->spot == spot;

        newSpotFrames = !isSameSpot && newSpot == spot ? newSpotFrames + 1 : 0;
        newSpot       = spot;
        if (isSameSpot)
            pCopy->addHudImage(*hud.image);

        const bool isCanvasMissed = result.pCopy && result.pCopy == pCopy && pCopy->getCanvas() && !result.isOnCanvas;
        missedCanvasFrames        = isCanvasMissed ? missedCanvasFrames + 1 : 0;

        const bool isNewSpot = newSpotFrames >= FRAMES_BEFORE_CHANGE;
        if (isNewSpot)
            hasCanvasFailed = false;
        if (isSameSpot && missedCanvasFrames > FRAMES_BEFORE_CANVAS_CHANGE)
        {
            Logger::info("can't draw this HUD again, so the effects aren't visible behind it");
            hasCanvasFailed = true;
        }

        const bool hasOldOptions = isSameSpot
                                   && ((pCopy->getCanvas() != nullptr) != wantsCanvas() || pCopy->getMaskedInput() != getMaskedInput(spot)
                                       || pCopy->hasPlace(AFTER_HUD) != wantsCopyAfterHud(spot, swapchainFormat));
        if (!isNewSpot && !hasOldOptions)
            return;

        newSpotFrames      = 0;
        missedCanvasFrames = 0;
        if (isNewSpot)
            Logger::info("found the HUD: " + describeHud(hud));

        try
        {
            std::vector<HudCopyPlace> places = {BEFORE_HUD, AFTER_COVER};
            if (wantsCopyAfterHud(spot, swapchainFormat))
                places.push_back(AFTER_HUD);
            pCopy = std::make_shared<HudCopy>(pLogicalDevice, spot, places, swapchainFormat, createCanvas(spot), getMaskedInput(spot));
            pCopy->addHudImage(*hud.image);
        }
        catch (const std::exception& e)
        {
            Logger::err(std::string("Failed to create the images without the HUD: ") + e.what());
            pCopy     = nullptr;
            active    = false;
            hasFailed = true;
        }
    }

    std::unique_ptr<const HudCanvas> HudFinder::createCanvas(const HudSpot& spot)
    {
        if (!wantsCanvas())
            return nullptr;

        try
        {
            return std::make_unique<HudCanvas>(pLogicalDevice, spot.extent, spot.hudFormat);
        }
        catch (const std::exception& e)
        {
            Logger::err(std::string("Failed to create the images for the HUD: ") + e.what());
            hasCanvasFailed = true;
            return nullptr;
        }
    }

    bool HudFinder::wantsCopyAfterHud(const HudSpot& spot, VkFormat swapchainFormat) const
    {
        return needsColorChange && canCopyColors(spot.format, swapchainFormat);
    }

    std::shared_ptr<const MaskedInput> HudFinder::getMaskedInput(const HudSpot& spot) const
    {
        if (!pMaskedInput || pMaskedInput->extent.width != spot.extent.width || pMaskedInput->extent.height != spot.extent.height)
            return nullptr;

        // The blit would convert the colors
        return isSRGB(pMaskedInput->format) == isSRGB(spot.format) ? pMaskedInput : nullptr;
    }

    void HudFinder::updateStatus(const std::optional<ImageHistory>& hud, const FrameWithoutHud& result)
    {
        currentStatus.hud = hud ? hud : currentStatus.hud;
        currentStatus.huds += hud.has_value();
        currentStatus.copies += result.pCopy != nullptr;
        currentStatus.canvases += result.isOnCanvas;
        if (++currentStatus.frames == STATUS_FRAME_COUNT)
            lastStatus = std::exchange(currentStatus, {});
    }

    void HudFinder::setHudShare(float share)
    {
        scoped_lock l(mutex);
        hudShare = share;
    }

    void HudFinder::setColorChange(ColorChangeState state)
    {
        scoped_lock l(mutex);
        colorChange = state;
        if (state == ColorChangeState::Known)
            framesWithFullCopy = FRAMES_WITH_FULL_COPY;
    }

    std::string HudFinder::getStatus() const
    {
        scoped_lock l(mutex);
        if (!lastStatus.frames)
            return "Looking for the HUD...";
        if (!lastStatus.hud)
            return "No HUD found.";

        const std::string share = hudShare ? "\nIt covers " + std::to_string(std::lround(*hudShare * 100)) + "% of the screen." : "";
        const std::string total = " of the last " + std::to_string(lastStatus.frames) + " frames";
        const std::string canvas = wantsCanvas() ? "\nEffects are visible behind it in " + std::to_string(lastStatus.canvases) + total + "." : "";
        std::string colors;
        if (colorChange == ColorChangeState::Known)
            colors = "\nThe game changes the colors after the HUD, this is corrected.";
        if (colorChange == ColorChangeState::Unclear)
            colors = "\nThe game changes the image after the HUD in a way that can't be corrected.";
        return "HUD: " + describeHud(*lastStatus.hud) + ".\nFound in " + std::to_string(lastStatus.huds) + " and copied in "
               + std::to_string(lastStatus.copies) + total + (lastStatus.hud->image->canBeCopied ? "." : ". The game doesn't allow copies of this image.") + canvas + share + colors;
    }
} // namespace vkBasalt
