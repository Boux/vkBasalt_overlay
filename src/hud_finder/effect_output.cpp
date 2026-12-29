#include "hud_finder/effect_output.hpp"

#include "command_buffer.hpp"
#include "effect_hud_mask.hpp"
#include "format.hpp"
#include "logical_swapchain.hpp"
#include "queue.hpp"

namespace vkBasalt
{
    void EffectOutput::draw(const LogicalSwapchain& swapchain,
                            const FrameWithoutHud&  frame,
                            std::optional<bool>     isFlipped,
                            uint32_t                imageIndex,
                            PresentCommands&        commands)
    {
        if (frame.pCopy)
            setCopy(swapchain.pLogicalDevice, frame.pCopy);

        const bool usesCanvas = frame.isOnCanvas && isFlipped;
        Mask& mask = usesCanvas ? canvasMasks[*isFlipped] : compareMask;
        if (!mask.pEffect)
            mask = createMask(swapchain, usesCanvas ? pCopy->getCanvas() : nullptr, isFlipped.value_or(false));
        commands.commandBuffers.push_back(mask.commandBuffers[imageIndex]);
    }

    EffectOutput::Mask EffectOutput::createMask(const LogicalSwapchain& swapchain, const HudCanvas* pCanvas, bool isFlipped)
    {
        LogicalDevice* pLogicalDevice = swapchain.pLogicalDevice;
        const auto     firstFakeImage = swapchain.fakeImages.begin();

        Mask mask;
        mask.pEffect = std::make_shared<HudMaskEffect>(pLogicalDevice,
                                                       pLogicalDevice->supportsMutableFormat ? convertToUNORM(swapchain.format) : swapchain.format,
                                                       swapchain.imageExtent,
                                                       swapchain.getEffectInputImages(swapchain.effects.size()),
                                                       swapchain.getEffectInputImages(0),
                                                       std::vector<VkImage>(firstFakeImage, firstFakeImage + swapchain.imageCount),
                                                       swapchain.images,
                                                       pCanvas,
                                                       isFlipped);
        mask.commandBuffers = recordEffect(pLogicalDevice, swapchain.imageCount, mask.pEffect);
        return mask;
    }

    void EffectOutput::destroyMask(LogicalDevice* pLogicalDevice, Mask& mask)
    {
        freeCommandBuffers(pLogicalDevice, mask.commandBuffers);
        mask.pEffect = nullptr;
    }

    void EffectOutput::setCopy(LogicalDevice* pLogicalDevice, const std::shared_ptr<const HudCopy>& pNewCopy)
    {
        if (pCopy == pNewCopy)
            return;

        if (pCopy)
            waitForQueue(pLogicalDevice);
        for (Mask& mask : canvasMasks)
            destroyMask(pLogicalDevice, mask);
        pCopy = pNewCopy;
    }

    void EffectOutput::destroy(LogicalDevice* pLogicalDevice)
    {
        destroyMask(pLogicalDevice, compareMask);
        for (Mask& mask : canvasMasks)
            destroyMask(pLogicalDevice, mask);
        pCopy = nullptr;
    }
} // namespace vkBasalt
