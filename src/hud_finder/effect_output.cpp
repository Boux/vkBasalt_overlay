#include "hud_finder/effect_output.hpp"

#include "effect_hud_mask.hpp"
#include "format.hpp"
#include "logical_swapchain.hpp"
#include "queue.hpp"

namespace vkBasalt
{
    void EffectOutput::draw(const LogicalSwapchain&                 swapchain,
                            const FrameWithoutHud&                  frame,
                            uint32_t                                inputIndex,
                            std::optional<bool>                     isFlipped,
                            std::shared_ptr<const ColorCurveBuffer> pCurves,
                            uint32_t                                imageIndex,
                            PresentCommands&                        commands)
    {
        if (frame.pCopy)
            setCopy(swapchain.pLogicalDevice, frame.pCopy);

        const bool usesCanvas = frame.isOnCanvas && isFlipped;
        RecordedEffect& mask = usesCanvas ? canvasMasks[pCurves != nullptr][*isFlipped] : compareMask;
        if (!mask.pEffect)
            mask = createMask(swapchain, usesCanvas ? pCopy->getCanvas() : nullptr, isFlipped.value_or(false), std::move(pCurves));
        commands.commandBuffers.push_back(mask.commandBuffers[inputIndex * swapchain.imageCount + imageIndex]);
    }

    RecordedEffect EffectOutput::createMask(const LogicalSwapchain&                 swapchain,
                                            const HudCanvas*                        pCanvas,
                                            bool                                    isFlipped,
                                            std::shared_ptr<const ColorCurveBuffer> pCurves)
    {
        LogicalDevice*             pLogicalDevice = swapchain.pLogicalDevice;
        const std::vector<VkImage> inputs         = swapchain.getEffectInputImages(0);
        const uint32_t             inputCount     = pCurves ? 1 : inputs.size();  // With curves, it's always the drawn one

        std::vector<VkImage> imagesWithoutHud, finishedImages, outputImages;
        for (uint32_t input = 0; input < inputCount; input++)
        {
            imagesWithoutHud.insert(imagesWithoutHud.end(), swapchain.imageCount, inputs[input]);
            finishedImages.insert(finishedImages.end(), swapchain.fakeImages.begin(), swapchain.fakeImages.begin() + swapchain.imageCount);
            outputImages.insert(outputImages.end(), swapchain.images.begin(), swapchain.images.end());
        }
        const uint32_t             count = outputImages.size();
        const std::vector<VkImage> imagesWithEffects(count, swapchain.getEffectInputImages(swapchain.effects.size()).front());

        RecordedEffect mask;
        mask.pEffect = std::make_shared<HudMaskEffect>(pLogicalDevice,
                                                       pLogicalDevice->supportsMutableFormat ? convertToUNORM(swapchain.format) : swapchain.format,
                                                       swapchain.imageExtent,
                                                       imagesWithEffects,
                                                       imagesWithoutHud,
                                                       finishedImages,
                                                       outputImages,
                                                       pCanvas,
                                                       isFlipped,
                                                       std::move(pCurves));
        mask.commandBuffers = recordEffect(pLogicalDevice, count, mask.pEffect);
        return mask;
    }

    void EffectOutput::destroyCanvasMasks(LogicalDevice* pLogicalDevice)
    {
        for (std::array<RecordedEffect, 2>& masks : canvasMasks)
        {
            for (RecordedEffect& mask : masks)
                destroyEffect(pLogicalDevice, mask);
        }
    }

    void EffectOutput::setCopy(LogicalDevice* pLogicalDevice, const std::shared_ptr<const HudCopy>& pNewCopy)
    {
        if (pCopy == pNewCopy)
            return;

        if (pCopy)
            waitForQueue(pLogicalDevice);
        destroyCanvasMasks(pLogicalDevice);
        pCopy = pNewCopy;
    }

    void EffectOutput::destroy(LogicalDevice* pLogicalDevice)
    {
        destroyEffect(pLogicalDevice, compareMask);
        destroyCanvasMasks(pLogicalDevice);
        pCopy = nullptr;
    }
} // namespace vkBasalt
