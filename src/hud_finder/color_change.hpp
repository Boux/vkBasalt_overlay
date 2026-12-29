#ifndef COLOR_CHANGE_HPP_INCLUDED
#define COLOR_CHANGE_HPP_INCLUDED

#include <array>
#include <cstdint>
#include <vector>

#include "hud_finder/hud_finder.hpp"

namespace vkBasalt
{
    // What the game turns every red, green and blue value into after it has drawn the HUD. Same layout as in color_curve.h
    struct ColorCurve
    {
        static constexpr size_t LEVEL_COUNT = 256;

        std::array<std::array<float, 4>, LEVEL_COUNT> finishedColors;  // The alpha value is how far off this can be
        std::array<std::array<float, 4>, LEVEL_COUNT> hudColors;       // The other way around: from the finished image to the one with the HUD

        std::array<uint8_t, 3> toFinished(const std::array<uint8_t, 3>& color) const;
    };

    // Finds out if the game changes the colors of the whole image after the HUD, like with a gamma or brightness setting.
    // It compares the image right after the HUD with the finished one. Both have the HUD, so it can't be mistaken for this.
    class ColorChange
    {
    public:
        ColorChange();

        // RGBA pixels of the image right after the HUD, and of the finished image at the same places
        void add(const std::vector<uint8_t>& hudPixels, const std::vector<uint8_t>& finishedPixels);

        const ColorCurve* getCurve() const { return state == ColorChangeState::Known ? &usedCurve : nullptr; }  // Null if there's nothing to correct
        ColorChangeState  getState() const { return state; }

    private:
        // What we know about one of the 256 values of a color channel
        struct Level
        {
            float color  = 0;  // In the finished image
            float weight = 0;  // Number of pixels that had it
        };

        using Levels = std::array<std::array<Level, ColorCurve::LEVEL_COUNT>, 3>;

        void setState(ColorChangeState newState);
        void fitCurve(const std::vector<uint8_t>& hudPixels, const std::vector<uint8_t>& finishedPixels);
        void keepFittingPixels(const std::vector<uint8_t>& hudPixels, const std::vector<uint8_t>& finishedPixels);
        void addPixels(const std::vector<uint8_t>& hudPixels, const std::vector<uint8_t>& finishedPixels);
        void addChannel(const std::vector<uint8_t>& hudPixels, const std::vector<uint8_t>& finishedPixels, size_t channel);
        void updateCurve();
        void updateSlack(const ColorCurve& lastCurve);  // And the curve for the other way around

        Levels                                     levels    = {};
        std::array<float, ColorCurve::LEVEL_COUNT> distances = {};  // To the closest level that we know

        // Only used by fitCurve, to keep the memory
        std::array<std::vector<uint8_t>, ColorCurve::LEVEL_COUNT> samples;
        std::vector<uint8_t>                                      fittingHudPixels;
        std::vector<uint8_t>                                      fittingFinishedPixels;

        ColorCurve       curve;      // From the last comparison
        ColorCurve       usedCurve;  // The last one that explains the image
        ColorChangeState state        = ColorChangeState::None;
        uint32_t         unclearCount = 0;  // Comparisons in a row
    };
} // namespace vkBasalt

#endif // COLOR_CHANGE_HPP_INCLUDED
