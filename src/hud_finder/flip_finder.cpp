#include "hud_finder/flip_finder.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numeric>

#include "hud_finder/color_change.hpp"

namespace vkBasalt
{
    namespace
    {
        constexpr uint32_t SMALL_SIZE  = 32;
        constexpr size_t   PIXEL_COUNT = SMALL_SIZE * SMALL_SIZE;
        constexpr size_t   IMAGE_BYTES = PIXEL_COUNT * 4;

        constexpr int SAME_COLOR = 2;  // Like in hud_mask.frag.glsl

        constexpr float MIN_SIMILARITY = 0.5f;  // Below this, a menu can cover the whole game
        constexpr float MIN_DIFFERENCE = 0.1f;

        using SmallImage = std::array<float, PIXEL_COUNT>;

        // Without the average brightness and the contrast, because games can also change those after the HUD
        SmallImage readShapes(const uint8_t* pPixels)
        {
            SmallImage image;
            for (size_t i = 0; i < PIXEL_COUNT; i++)
                image[i] = pPixels[i * 4] + pPixels[i * 4 + 1] + pPixels[i * 4 + 2];

            const float average = std::accumulate(image.begin(), image.end(), 0.0f) / PIXEL_COUNT;
            for (float& pixel : image)
                pixel -= average;

            const float contrast = std::sqrt(std::inner_product(image.begin(), image.end(), image.begin(), 0.0f));
            for (float& pixel : image)
                pixel /= std::max(contrast, 1.0f);
            return image;
        }

        size_t getFlippedIndex(size_t i)
        {
            return (SMALL_SIZE - 1 - i / SMALL_SIZE) * SMALL_SIZE + i % SMALL_SIZE;
        }

        SmallImage flip(const SmallImage& image)
        {
            SmallImage flipped;
            for (size_t i = 0; i < PIXEL_COUNT; i++)
                flipped[i] = image[getFlippedIndex(i)];
            return flipped;
        }

        bool isSamePixel(const uint8_t* pA, const uint8_t* pB)
        {
            return std::equal(pA, pA + 3, pB, [](uint8_t a, uint8_t b) { return std::abs(a - b) <= SAME_COLOR; });
        }

        float getHudShare(const uint8_t* pCopyPixels, const uint8_t* pFinishedPixels, bool isFlipped, const ColorCurve* pCurve)
        {
            size_t hudPixels = 0;
            for (size_t i = 0; i < PIXEL_COUNT; i++)
            {
                const uint8_t*               pCopyPixel = pCopyPixels + (isFlipped ? getFlippedIndex(i) : i) * 4;
                const std::array<uint8_t, 3> color      = {pCopyPixel[0], pCopyPixel[1], pCopyPixel[2]};
                hudPixels += !isSamePixel((pCurve ? pCurve->toFinished(color) : color).data(), pFinishedPixels + i * 4);
            }
            return (float) hudPixels / PIXEL_COUNT;
        }

        // 1 if they have the same shapes, around 0 if they have nothing in common
        float getSimilarity(const SmallImage& a, const SmallImage& b)
        {
            return std::inner_product(a.begin(), a.end(), b.begin(), 0.0f);
        }
    } // namespace

    FlipFinder::FlipFinder(
        LogicalDevice* pLogicalDevice, VkImage copy, std::vector<VkImage> finishedImages, VkExtent2D imageExtent, VkFormat swapchainFormat)
        : ImageComparison(pLogicalDevice, copy, false, std::move(finishedImages), imageExtent, swapchainFormat, SMALL_SIZE, VK_FILTER_LINEAR)
    {
    }

    std::optional<FlipFinder::Result> FlipFinder::getResult(std::optional<bool> lastAnswer, const ColorCurve* pCurve)
    {
        const std::optional<std::vector<uint8_t>> pixels = getPixels();
        if (!pixels)
            return std::nullopt;

        const uint8_t* pCopyPixels     = pixels->data();
        const uint8_t* pFinishedPixels = pixels->data() + IMAGE_BYTES;

        const SmallImage copyShapes     = readShapes(pCopyPixels);
        const SmallImage finishedShapes = readShapes(pFinishedPixels);
        const float      upright        = getSimilarity(copyShapes, finishedShapes);
        const float      flipped        = getSimilarity(copyShapes, flip(finishedShapes));
        const bool       isClear        = std::max(upright, flipped) > MIN_SIMILARITY && std::abs(upright - flipped) > MIN_DIFFERENCE;
        const bool       isFlipped      = lastAnswer && !isClear ? *lastAnswer : flipped > upright;
        return Result{isFlipped, getHudShare(pCopyPixels, pFinishedPixels, isFlipped, pCurve)};
    }
} // namespace vkBasalt
