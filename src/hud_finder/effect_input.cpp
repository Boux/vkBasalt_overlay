#include "hud_finder/effect_input.hpp"

#include "command_buffer.hpp"
#include "effect_transfer.hpp"
#include "logical_swapchain.hpp"

namespace vkBasalt
{
    void EffectInput::draw(const LogicalSwapchain& swapchain, const FrameWithoutHud& frame, uint32_t imageIndex, PresentCommands& commands)
    {
        const std::vector<VkImage> targets(swapchain.imageCount, swapchain.getMaskedInputImage());
        pUsedCurves = nullptr;
        if (!frame.pCopy || !uprightCopy.prepare(swapchain, targets, frame, imageIndex, commands, colorCorrection.getCurve()))
            return drawFinishedImage(swapchain, targets, imageIndex, commands);

        if (uprightCopy.getFlip())
            pUsedCurves = colorCorrection.draw(swapchain, targets, frame, *uprightCopy.getFlip(), imageIndex, commands);
        if (!pUsedCurves)
            uprightCopy.draw(frame.place, imageIndex, commands);
    }

    void EffectInput::drawFinishedImage(
        const LogicalSwapchain& swapchain, const std::vector<VkImage>& targets, uint32_t imageIndex, PresentCommands& commands)
    {
        if (finishedImageCommands.empty())
        {
            const auto pEffect = std::make_shared<TransferEffect>(
                swapchain.pLogicalDevice, swapchain.format, swapchain.imageExtent, swapchain.fakeImages, targets, nullptr);
            finishedImageCommands = recordEffect(swapchain.pLogicalDevice, swapchain.imageCount, pEffect);
        }
        commands.commandBuffers.push_back(finishedImageCommands[imageIndex]);
    }

    void EffectInput::destroy(LogicalDevice* pLogicalDevice)
    {
        uprightCopy.destroy(pLogicalDevice);
        colorCorrection.destroy(pLogicalDevice);
        pUsedCurves = nullptr;
        freeCommandBuffers(pLogicalDevice, finishedImageCommands);
    }
} // namespace vkBasalt
