#include "hud_finder/effect_input.hpp"

#include "command_buffer.hpp"
#include "effect_transfer.hpp"
#include "logical_swapchain.hpp"

namespace vkBasalt
{
    void EffectInput::draw(const LogicalSwapchain& swapchain, const FrameWithoutHud& frame, uint32_t imageIndex, PresentCommands& commands)
    {
        const std::vector<VkImage> targets(swapchain.imageCount, swapchain.getMaskedInputImage());
        if (frame.pCopy && uprightCopy.draw(swapchain, targets, frame, imageIndex, commands))
            return;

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
        freeCommandBuffers(pLogicalDevice, finishedImageCommands);
    }
} // namespace vkBasalt
