#include "hud_finder/color_correction.hpp"

#include <algorithm>

#include "effect_hud_input.hpp"
#include "format.hpp"
#include "logger.hpp"
#include "logical_swapchain.hpp"
#include "queue.hpp"

namespace vkBasalt
{
    namespace
    {
        constexpr uint32_t SMALL_SIZE  = HudCopy::SMALL_SIZE;
        constexpr size_t   ROW_BYTES   = SMALL_SIZE * 4;
        constexpr size_t   IMAGE_BYTES = SMALL_SIZE * ROW_BYTES;

        void flip(std::vector<uint8_t>& pixels)
        {
            for (size_t row = 0; row < SMALL_SIZE / 2; row++)
                std::swap_ranges(pixels.begin() + row * ROW_BYTES, pixels.begin() + (row + 1) * ROW_BYTES, pixels.end() - (row + 1) * ROW_BYTES);
        }
    } // namespace

    std::shared_ptr<const ColorCurveBuffer> ColorCorrection::draw(const LogicalSwapchain&     swapchain,
                                                                  const std::vector<VkImage>& targets,
                                                                  const FrameWithoutHud&      frame,
                                                                  bool                        isFlipped,
                                                                  uint32_t                    imageIndex,
                                                                  PresentCommands&            commands)
    {
        if (pCopy != frame.pCopy)
            setCopy(swapchain, frame.pCopy);
        if (!pComparison || !frame.isCopiedAfterHud)
            return nullptr;

        LogicalDevice* pLogicalDevice = swapchain.pLogicalDevice;
        compare(pLogicalDevice, isFlipped, imageIndex, commands);
        if (!change.getCurve() || !frame.isFullyCopiedAfterHud)
            return nullptr;

        RecordedEffect& effect = effects[frame.place][isFlipped];
        if (!effect.pEffect)
        {
            const VkFormat             format = convertToUNORM(swapchain.format);
            const std::vector<VkImage> finishedImages(swapchain.fakeImages.begin(), swapchain.fakeImages.begin() + swapchain.imageCount);
            effect.pEffect        = std::make_shared<HudInputEffect>(pLogicalDevice, format, finishedImages, targets, *pCopy, frame.place, isFlipped, pCurves);
            effect.commandBuffers = recordEffect(pLogicalDevice, swapchain.imageCount, effect.pEffect);
        }
        pCurves->write(imageIndex, *change.getCurve());
        commands.commandBuffers.push_back(effect.commandBuffers[imageIndex]);
        return pCurves;
    }

    void ColorCorrection::compare(LogicalDevice* pLogicalDevice, bool isFlipped, uint32_t imageIndex, PresentCommands& commands)
    {
        if (const std::optional<std::vector<uint8_t>> pixels = pComparison->getPixels())
        {
            std::vector<uint8_t> hudPixels(pixels->begin(), pixels->begin() + IMAGE_BYTES);
            if (isFlipped)
                flip(hudPixels);
            change.add(hudPixels, {pixels->begin() + IMAGE_BYTES, pixels->end()});
            pLogicalDevice->hudFinder->setColorChange(change.getState());
            return;
        }

        // There's only one fence for each frame, and FlipFinder can already use it
        if (commands.fence)
            return;

        commands.fence = pComparison->start();
        if (commands.fence)
            commands.commandBuffers.push_back(comparisonCommands[imageIndex]);
    }

    void ColorCorrection::setCopy(const LogicalSwapchain& swapchain, const std::shared_ptr<const HudCopy>& pNewCopy)
    {
        LogicalDevice* pLogicalDevice = swapchain.pLogicalDevice;
        if (pCopy)
            waitForQueue(pLogicalDevice);
        destroyEffects(pLogicalDevice);
        pCopy = pNewCopy;
        if (!pCopy->hasPlace(AFTER_HUD))
        {
            change = {};
            return;
        }

        try
        {
            if (!pCurves)
                pCurves = std::make_shared<ColorCurveBuffer>(pLogicalDevice, swapchain.imageCount);
            pComparison = std::make_shared<ImageComparison>(
                pLogicalDevice, pCopy->getImage(SMALL_AFTER_HUD), true, swapchain.fakeImages, pCopy->spot.extent, swapchain.format, SMALL_SIZE, VK_FILTER_NEAREST);
            comparisonCommands = recordEffect(pLogicalDevice, swapchain.imageCount, pComparison);
        }
        catch (const std::exception& e)
        {
            Logger::err(std::string("Failed to check if the game changes the colors after the HUD: ") + e.what());
        }
    }

    void ColorCorrection::destroyEffects(LogicalDevice* pLogicalDevice)
    {
        freeCommandBuffers(pLogicalDevice, comparisonCommands);
        pComparison = nullptr;
        for (std::array<RecordedEffect, 2>& placeEffects : effects)
        {
            for (RecordedEffect& effect : placeEffects)
                destroyEffect(pLogicalDevice, effect);
        }
        pCopy = nullptr;
    }

    void ColorCorrection::destroy(LogicalDevice* pLogicalDevice)
    {
        destroyEffects(pLogicalDevice);
        pCurves = nullptr;
    }
} // namespace vkBasalt
