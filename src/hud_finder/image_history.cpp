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
        }
        history.hudDraws += later.hudDraws;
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

    void ImageHistories::forgetCopies()
    {
        copyCounts = {};
        for (ImageHistory& history : histories)
            history.copies = {};
    }
} // namespace vkBasalt
