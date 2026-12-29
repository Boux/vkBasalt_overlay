#include "hud_finder/color_change.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <numeric>

namespace vkBasalt
{
    namespace
    {
        constexpr float MAX_LEVEL = ColorCurve::LEVEL_COUNT - 1;

        constexpr float SAME_COLOR = 2;  // Like in hud_mask.frag.glsl
        constexpr float FITS       = 4;  // Games can round or dither the finished image

        constexpr float MIN_FITTING_SHARE = 0.8f;   // The rest can be something that's drawn later, like the Steam overlay
        constexpr float MIN_CHANGED_SHARE = 0.01f;

        constexpr uint32_t ROUNDS_WITHOUT_LATER_PIXELS = 2;

        constexpr float MAX_WEIGHT = 256;  // So that new pixels still count

        // Fades can look different for a moment
        constexpr uint32_t COMPARISONS_BEFORE_UNCLEAR = 3;

        // The curve is only used some frames after the comparison, and fades continue in the meantime
        constexpr float SLACK_FOR_CHANGE   = 2;
        constexpr float SLACK_FOR_DISTANCE = 0.25f;  // For levels that weren't in the image, for each level to the closest one that was

        constexpr float SLOPE_DISTANCE = 32;

        struct Point
        {
            float level;
            float color;
            float weight;
        };

        bool isDarker(const Point& a, const Point& b)
        {
            return a.color < b.color;
        }

        float getMedianColor(const std::vector<Point>& sortedPoints)
        {
            const float total  = std::accumulate(sortedPoints.begin(), sortedPoints.end(), 0.0f, [](float sum, const Point& point) { return sum + point.weight; });
            float       weight = 0;
            const auto  median = std::find_if(sortedPoints.begin(), sortedPoints.end(), [&](const Point& point) { return (weight += point.weight) >= total / 2; });
            return median == sortedPoints.end() ? sortedPoints.back().color : median->color;
        }

        // A brighter color never gets darker than another one. Where some levels say otherwise, this uses their median, because
        // things that are drawn later can cover all pixels of a level.
        std::vector<Point> getIncreasing(const std::vector<Point>& points)
        {
            struct Block
            {
                std::vector<Point> sortedPoints;
                float              color;
            };
            std::vector<Block> blocks;
            for (const Point& point : points)
            {
                blocks.push_back({{point}, point.color});
                while (blocks.size() > 1 && blocks[blocks.size() - 2].color > blocks.back().color)
                {
                    const std::vector<Point> last = std::move(blocks.back().sortedPoints);
                    blocks.pop_back();
                    std::vector<Point>& block  = blocks.back().sortedPoints;
                    const auto          middle = block.insert(block.end(), last.begin(), last.end());
                    std::inplace_merge(block.begin(), middle, block.end(), isDarker);
                    blocks.back().color = getMedianColor(block);
                }
            }

            std::vector<Point> result = points;
            auto               it     = result.begin();
            for (const Block& block : blocks)
                it = std::for_each_n(it, block.sortedPoints.size(), [&](Point& point) { point.color = block.color; });
            return result;
        }

        // Continues the curve above its last point. Only the brightest level can become white, because hudColors couldn't tell the
        // levels apart otherwise.
        float extrapolate(const std::vector<Point>& points, float level)
        {
            const Point& last     = points.back();
            const auto   it       = std::find_if(points.rbegin(), points.rend(), [&](const Point& point) { return point.level <= last.level - SLOPE_DISTANCE; });
            const Point  start    = it == points.rend() ? Point{} : *it;
            const float  slope    = last.level > start.level ? (last.color - start.color) / (last.level - start.level) : 1.0f;
            const float  maxSlope = (MAX_LEVEL - last.color) / (MAX_LEVEL - last.level);
            return last.color + (level - last.level) * std::min(slope, maxSlope);
        }

        struct CurvePoint
        {
            float color;
            float distance;  // To the closest level that we know
        };

        CurvePoint getCurvePoint(const std::vector<Point>& points, float level)
        {
            const auto next = std::lower_bound(points.begin(), points.end(), level, [](const Point& point, float level) { return point.level < level; });
            if (next == points.end())
                return {extrapolate(points, level), level - points.back().level};
            if (next->level == level)
                return {next->color, 0};
            if (next == points.begin())
                return {next->color * level / next->level, next->level - level};

            const Point& last  = *std::prev(next);
            const float  share = (level - last.level) / (next->level - last.level);
            return {last.color + (next->color - last.color) * share, std::min(level - last.level, next->level - level)};
        }

        // The level that becomes this color
        float findLevel(const std::array<std::array<float, 4>, ColorCurve::LEVEL_COUNT>& colors, size_t channel, float color)
        {
            const auto next =
                std::lower_bound(colors.begin(), colors.end(), color, [&](const std::array<float, 4>& a, float b) { return a[channel] < b; });
            if (next == colors.end())
                return 1.0f;
            if (next == colors.begin())
                return 0.0f;

            const float low  = (*std::prev(next))[channel];
            const float high = (*next)[channel];
            return (std::distance(colors.begin(), next) - 1 + (color - low) / (high - low)) / MAX_LEVEL;
        }

        ColorCurve getUnchangedCurve()
        {
            ColorCurve curve;
            for (size_t i = 0; i < ColorCurve::LEVEL_COUNT; i++)
            {
                const float color       = i / MAX_LEVEL;
                curve.finishedColors[i] = {color, color, color, 0};
                curve.hudColors[i]      = {color, color, color, 0};
            }
            return curve;
        }

        // How far off the worst color channel is, compared to what the curve turns the pixel into
        float getMaxDifference(const ColorCurve& curve, const uint8_t* pHudPixel, const uint8_t* pFinishedPixel)
        {
            float difference = 0;
            for (size_t channel = 0; channel < 3; channel++)
                difference = std::max(difference, std::abs(curve.finishedColors[pHudPixel[channel]][channel] * MAX_LEVEL - pFinishedPixel[channel]));
            return difference;
        }

        // The share of the pixels where the two images are more different than that
        float getDifferentShare(
            const ColorCurve& curve, const std::vector<uint8_t>& hudPixels, const std::vector<uint8_t>& finishedPixels, float maxDifference)
        {
            size_t count = 0;
            for (size_t i = 0; i < hudPixels.size(); i += 4)
                count += getMaxDifference(curve, &hudPixels[i], &finishedPixels[i]) > maxDifference;
            return count * 4.0f / hudPixels.size();
        }
    } // namespace

    std::array<uint8_t, 3> ColorCurve::toFinished(const std::array<uint8_t, 3>& color) const
    {
        std::array<uint8_t, 3> finished;
        for (size_t channel = 0; channel < finished.size(); channel++)
            finished[channel] = std::lround(finishedColors[color[channel]][channel] * MAX_LEVEL);
        return finished;
    }

    ColorChange::ColorChange() : curve(getUnchangedCurve()), usedCurve(curve)
    {
    }

    void ColorChange::add(const std::vector<uint8_t>& hudPixels, const std::vector<uint8_t>& finishedPixels)
    {
        static const ColorCurve UNCHANGED      = getUnchangedCurve();
        const float             unchangedShare = getDifferentShare(UNCHANGED, hudPixels, finishedPixels, SAME_COLOR);
        if (unchangedShare < MIN_CHANGED_SHARE)
        {
            levels = {};
            curve  = UNCHANGED;
            setState(ColorChangeState::None);
            return;
        }

        const auto isExplained = [&] { return getDifferentShare(curve, hudPixels, finishedPixels, FITS) <= 1 - MIN_FITTING_SHARE; };

        // The game does something else now, so the older images don't tell anything anymore
        if (!isExplained())
            levels = {};
        fitCurve(hudPixels, finishedPixels);
        if (!isExplained())
        {
            setState(ColorChangeState::Unclear);
            return;
        }

        // Pixels that the curve doesn't explain either can be something that's drawn later
        const float curveShare = getDifferentShare(curve, hudPixels, finishedPixels, SAME_COLOR);
        setState(unchangedShare - curveShare >= MIN_CHANGED_SHARE ? ColorChangeState::Known : ColorChangeState::None);
    }

    void ColorChange::setState(ColorChangeState newState)
    {
        unclearCount = newState == ColorChangeState::Unclear ? unclearCount + 1 : 0;
        if (newState == ColorChangeState::Unclear && unclearCount < COMPARISONS_BEFORE_UNCLEAR)
            return;

        state = newState;
        if (state == ColorChangeState::Known)
            usedCurve = curve;
    }

    void ColorChange::fitCurve(const std::vector<uint8_t>& hudPixels, const std::vector<uint8_t>& finishedPixels)
    {
        const ColorCurve lastCurve  = curve;
        const Levels     lastLevels = levels;
        addPixels(hudPixels, finishedPixels);
        updateCurve();

        // Something that's drawn later can seem to fit in one color channel, but rarely in all of them. So this leaves out all
        // channels of the pixels that don't fit.
        for (uint32_t i = 0; i < ROUNDS_WITHOUT_LATER_PIXELS; i++)
        {
            keepFittingPixels(hudPixels, finishedPixels);
            levels = lastLevels;
            addPixels(fittingHudPixels, fittingFinishedPixels);
            updateCurve();
        }
        updateSlack(lastCurve);
    }

    void ColorChange::keepFittingPixels(const std::vector<uint8_t>& hudPixels, const std::vector<uint8_t>& finishedPixels)
    {
        fittingHudPixels.clear();
        fittingFinishedPixels.clear();
        for (size_t i = 0; i < hudPixels.size(); i += 4)
        {
            if (getMaxDifference(curve, &hudPixels[i], &finishedPixels[i]) > FITS)
                continue;
            fittingHudPixels.insert(fittingHudPixels.end(), &hudPixels[i], &hudPixels[i] + 4);
            fittingFinishedPixels.insert(fittingFinishedPixels.end(), &finishedPixels[i], &finishedPixels[i] + 4);
        }
    }

    void ColorChange::addPixels(const std::vector<uint8_t>& hudPixels, const std::vector<uint8_t>& finishedPixels)
    {
        for (size_t channel = 0; channel < levels.size(); channel++)
            addChannel(hudPixels, finishedPixels, channel);
    }

    void ColorChange::addChannel(const std::vector<uint8_t>& hudPixels, const std::vector<uint8_t>& finishedPixels, size_t channel)
    {
        for (std::vector<uint8_t>& colors : samples)
            colors.clear();
        for (size_t i = channel; i < hudPixels.size(); i += 4)
            samples[hudPixels[i]].push_back(finishedPixels[i]);

        for (size_t i = 0; i < samples.size(); i++)
        {
            std::vector<uint8_t>& colors = samples[i];
            if (colors.empty())
                continue;

            const auto median = colors.begin() + colors.size() / 2;
            std::nth_element(colors.begin(), median, colors.end());

            Level&      level  = levels[channel][i];
            const float weight = level.weight + colors.size();
            level              = {(level.color * level.weight + *median * colors.size()) / weight, std::min(weight, MAX_WEIGHT)};
        }
    }

    void ColorChange::updateCurve()
    {
        distances = {};
        for (size_t channel = 0; channel < levels.size(); channel++)
        {
            std::vector<Point> points;
            for (size_t i = 0; i < ColorCurve::LEVEL_COUNT; i++)
            {
                const Level& level = levels[channel][i];
                if (level.weight)
                    points.push_back({(float) i, level.color, level.weight});
            }
            if (points.empty())
                continue;
            points = getIncreasing(points);

            for (size_t i = 0; i < ColorCurve::LEVEL_COUNT; i++)
            {
                const CurvePoint point           = getCurvePoint(points, i);
                curve.finishedColors[i][channel] = point.color / MAX_LEVEL;
                distances[i]                     = std::max(distances[i], point.distance / MAX_LEVEL);
            }
        }
    }

    void ColorChange::updateSlack(const ColorCurve& lastCurve)
    {
        for (size_t i = 0; i < ColorCurve::LEVEL_COUNT; i++)
        {
            std::array<float, 4>&       color     = curve.finishedColors[i];
            const std::array<float, 4>& lastColor = lastCurve.finishedColors[i];
            const float change = std::max({std::abs(color[0] - lastColor[0]), std::abs(color[1] - lastColor[1]), std::abs(color[2] - lastColor[2])});
            color[3]           = SLACK_FOR_CHANGE * change + SLACK_FOR_DISTANCE * distances[i];
            for (size_t channel = 0; channel < 3; channel++)
                curve.hudColors[i][channel] = findLevel(curve.finishedColors, channel, i / MAX_LEVEL);
        }
    }
} // namespace vkBasalt
