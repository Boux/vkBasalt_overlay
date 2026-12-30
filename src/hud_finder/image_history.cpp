#include "hud_finder/image_history.hpp"

#include <algorithm>

namespace vkBasalt
{
    void addToHistory(ImageHistory& history, const ImageHistory& later)
    {
        if (later.isCovered)
        {
            history = later;
            return;
        }

        if (!history.hudDraws)
        {
            history.hudOrder           = later.hudOrder;
            history.copies[BEFORE_HUD] = later.copies[BEFORE_HUD];
            history.hudFormat          = later.hudFormat;
        }
        if (later.hudDraws)
        {
            history.copies[AFTER_HUD]       = later.copies[AFTER_HUD];
            history.copies[SMALL_AFTER_HUD] = later.copies[SMALL_AFTER_HUD];
        }
        history.hudDraws += later.hudDraws;
        history.canvasDraws += later.canvasDraws;
    }

    void ImageHistories::add(const ImageHistory& later)
    {
        auto it = std::find_if(histories.begin(), histories.end(), [&](const ImageHistory& history) { return history.image == later.image; });
        if (it == histories.end())
            histories.push_back(later);
        else
            addToHistory(*it, later);
    }

    void ImageHistories::add(const ImageHistories& later)
    {
        for (ImageHistory history : later.histories)
        {
            history.hudOrder += hudCount;
            for (size_t place = 0; place < copyCounts.size(); place++)
                history.copies[place] += history.copies[place] ? copyCounts[place] : 0;
            add(history);
        }

        canvasDraws = later.canvasDraws + (later.hasCopiesWithoutHud() ? 0 : canvasDraws);

        hudCount += later.hudCount;
        for (size_t place = 0; place < copyCounts.size(); place++)
            copyCounts[place] += later.copyCounts[place];
    }

    ImageHistory ImageHistories::find(const std::shared_ptr<const RecordedImage>& image) const
    {
        auto it = std::find_if(histories.begin(), histories.end(), [&](const ImageHistory& history) { return history.image == image; });
        if (it != histories.end())
            return *it;

        ImageHistory history;
        history.image = image;
        return history;
    }

    uint32_t ImageHistories::addCopy(HudCopyPlace place)
    {
        if (isWithoutHud(place))
            canvasDraws = 0;
        return ++copyCounts[place];
    }

    bool ImageHistories::isCopiedWithoutHud(const ImageHistory& hud) const
    {
        return isLastCopy(BEFORE_HUD, hud.copies[BEFORE_HUD]) || isLastCopy(AFTER_COVER, hud.copies[AFTER_COVER]);
    }

    bool ImageHistories::isOnCanvas(const ImageHistory& hud) const
    {
        return isCopiedWithoutHud(hud) && hud.canvasDraws == hud.hudDraws && hud.canvasDraws == canvasDraws;
    }

    bool ImageHistories::hasCopiesWithoutHud() const
    {
        return copyCounts[BEFORE_HUD] || copyCounts[AFTER_COVER];
    }

    void ImageHistories::forgetCopies()
    {
        copyCounts  = {};
        canvasDraws = 0;
        for (ImageHistory& history : histories)
        {
            history.copies      = {};
            history.canvasDraws = 0;
        }
    }
} // namespace vkBasalt
