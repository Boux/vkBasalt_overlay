#include "hud_finder/hud_finder.hpp"

#include <algorithm>
#include <cmath>
#include <sstream>
#include <tuple>
#include <utility>

#include "hud_finder/command_buffers.hpp"
#include "logger.hpp"

namespace vkBasalt
{
    namespace
    {
        using scoped_lock = std::lock_guard<std::mutex>;

        // Menus and loading screens can look different for a moment
        constexpr uint32_t FRAMES_BEFORE_CHANGE = 3;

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

    void HudFinder::setActive(bool newActive)
    {
        scoped_lock l(mutex);
        hasFailed &= newActive;
        newActive &= !hasFailed;
        if (newActive == active)
            return;

        active = newActive;
        if (active)
            return;

        frame         = {};
        pCopy         = nullptr;
        newSpotFrames = 0;
        missedFrames  = 0;
        currentStatus = {};
        lastStatus    = {};
        hudShare      = std::nullopt;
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
    }

    FrameWithoutHud HudFinder::present(VkExtent2D swapchainExtent, VkFormat swapchainFormat)
    {
        if (!isActive())
            return {};

        scoped_lock l(mutex);
        screenExtent = swapchainExtent;

        const Frame                       lastFrame = std::exchange(frame, {});
        const std::optional<ImageHistory> hud       = findHud(lastFrame.histories.getAll());

        const FrameWithoutHud result   = hud ? findCopy(lastFrame, *hud) : FrameWithoutHud();
        const bool            isCopied = result.pCopy != nullptr;
        updateStatus(hud, isCopied);
        if (hud)
            updateCopy(*hud, isCopied, swapchainFormat);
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
                return {lastFrame.pCopy, place};
        }
        return {};
    }

    void HudFinder::updateCopy(const ImageHistory& hud, bool isCopied, VkFormat swapchainFormat)
    {
        if (!hud.image->canBeCopied)
            return;

        const HudSpot spot         = HudSpot::get(hud);
        const bool    isSameSpot   = pCopy && pCopy->spot == spot;
        const bool    hasAllPlaces = isSameSpot && pCopy->hasPlace(AFTER_COVER);

        missedFrames  = isSameSpot && !isCopied ? missedFrames + 1 : 0;
        newSpotFrames = !isSameSpot && newSpot == spot ? newSpotFrames + 1 : 0;
        newSpot       = spot;
        if (isSameSpot)
            pCopy->addHudImage(*hud.image);

        const bool isMissed = missedFrames > FRAMES_BEFORE_CHANGE && !hasAllPlaces;
        if (!isMissed && newSpotFrames < FRAMES_BEFORE_CHANGE)
            return;

        missedFrames  = 0;
        newSpotFrames = 0;
        Logger::info((isMissed ? "can't copy right before the HUD, trying earlier: " : "found the HUD: ") + describeHud(hud));

        try
        {
            pCopy = std::make_shared<HudCopy>(pLogicalDevice, spot, isMissed ? HUD_COPY_PLACE_COUNT : 1, swapchainFormat);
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

    void HudFinder::updateStatus(const std::optional<ImageHistory>& hud, bool isCopied)
    {
        currentStatus.hud = hud ? hud : currentStatus.hud;
        currentStatus.huds += hud.has_value();
        currentStatus.copies += isCopied;
        if (++currentStatus.frames == STATUS_FRAME_COUNT)
            lastStatus = std::exchange(currentStatus, {});
    }

    void HudFinder::setHudShare(float share)
    {
        scoped_lock l(mutex);
        hudShare = share;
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
        return "HUD: " + describeHud(*lastStatus.hud) + ".\nFound in " + std::to_string(lastStatus.huds) + " and copied in "
               + std::to_string(lastStatus.copies) + total + (lastStatus.hud->image->canBeCopied ? "." : ". The game doesn't allow copies of this image.") + share;
    }
} // namespace vkBasalt
