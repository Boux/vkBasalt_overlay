#include "hud_finder/effect_input.hpp"

#include "command_buffer.hpp"
#include "effect_transfer.hpp"
#include "logical_swapchain.hpp"

namespace vkBasalt
{
    namespace
    {
        // Effects expect their input in the layout of a finished image
        class CopyLayoutEffect : public Effect
        {
        public:
            CopyLayoutEffect(LogicalDevice* pLogicalDevice, std::vector<VkImage> images) : pLogicalDevice(pLogicalDevice), images(std::move(images)) {}

            void applyEffect(uint32_t imageIndex, VkCommandBuffer commandBuffer) override
            {
                VkImageMemoryBarrier barrier = {};
                barrier.sType                = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
                barrier.oldLayout            = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
                barrier.newLayout            = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
                barrier.srcQueueFamilyIndex  = VK_QUEUE_FAMILY_IGNORED;
                barrier.dstQueueFamilyIndex  = VK_QUEUE_FAMILY_IGNORED;
                barrier.image                = images[imageIndex];
                barrier.subresourceRange     = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
                pLogicalDevice->vkd.CmdPipelineBarrier(
                    commandBuffer, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 1, &barrier);
            }

        private:
            LogicalDevice*       pLogicalDevice;
            std::vector<VkImage> images;
        };
    } // namespace

    uint32_t EffectInput::draw(const LogicalSwapchain& swapchain, const FrameWithoutHud& frame, uint32_t imageIndex, PresentCommands& commands)
    {
        const std::vector<VkImage> targets(swapchain.imageCount, swapchain.pMaskedInput->getImages()[MaskedInput::DRAWN]);
        pUsedCurves = nullptr;
        if (!frame.pCopy || !uprightCopy.prepare(swapchain, targets, frame, imageIndex, commands, colorCorrection.getCurve()))
        {
            drawFinishedImage(swapchain, targets, imageIndex, commands);
            return MaskedInput::DRAWN;
        }

        if (uprightCopy.getFlip())
            pUsedCurves = colorCorrection.draw(swapchain, targets, frame, *uprightCopy.getFlip(), imageIndex, commands);
        if (pUsedCurves)
            return MaskedInput::DRAWN;

        if (canReadCopy(swapchain, frame))
        {
            const uint32_t inputIndex = MaskedInput::getIndex(frame.place);
            if (copyCommands.empty())
                copyCommands = recordEffect(swapchain.pLogicalDevice,
                                            MaskedInput::COUNT,
                                            std::make_shared<CopyLayoutEffect>(swapchain.pLogicalDevice, swapchain.pMaskedInput->getImages()));
            commands.commandBuffers.push_back(copyCommands[inputIndex]);
            return inputIndex;
        }

        uprightCopy.draw(frame.place, imageIndex, commands);
        return MaskedInput::DRAWN;
    }

    bool EffectInput::canReadCopy(const LogicalSwapchain& swapchain, const FrameWithoutHud& frame) const
    {
        return frame.pCopy->getMaskedInput() == swapchain.pMaskedInput && !uprightCopy.getFlip().value_or(false);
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
        freeCommandBuffers(pLogicalDevice, copyCommands);
    }
} // namespace vkBasalt
