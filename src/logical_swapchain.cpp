#include "logical_swapchain.hpp"

#include "fake_swapchain.hpp"
#include "queue.hpp"

namespace vkBasalt
{
    std::vector<VkImage> LogicalSwapchain::getEffectInputImages(size_t effectIndex) const
    {
        if (effectIndex == 0 && masksHud)
            return pMaskedInput->getImages();
        if (effectIndex == 0)
            return std::vector<VkImage>(fakeImages.begin(), fakeImages.begin() + imageCount);

        const uint32_t count = masksHud ? MaskedInput::COUNT : imageCount;
        return std::vector<VkImage>(count, fakeImages[imageCount + (effectIndex - 1) % INTERMEDIATE_IMAGE_COUNT]);
    }

    void LogicalSwapchain::destroy()
    {
        if (imageCount > 0)
        {
            waitForQueue(pLogicalDevice);

            effects.clear();
            defaultTransfer.reset();

            pLogicalDevice->vkd.FreeCommandBuffers(
                pLogicalDevice->device, pLogicalDevice->commandPool, commandBuffersEffect.size(), commandBuffersEffect.data());
            pLogicalDevice->vkd.FreeCommandBuffers(
                pLogicalDevice->device, pLogicalDevice->commandPool, commandBuffersNoEffect.size(), commandBuffersNoEffect.data());
            effectTimer.destroy(pLogicalDevice);
            depthInput.destroy(pLogicalDevice);
            effectInput.destroy(pLogicalDevice);
            effectOutput.destroy(pLogicalDevice);
            noHudView.destroy(pLogicalDevice);
            pMaskedInput = nullptr;
            Logger::debug("after free commandbuffer");

            pLogicalDevice->vkd.FreeMemory(pLogicalDevice->device, fakeImageMemory, nullptr);

            for (uint32_t i = 0; i < fakeImages.size(); i++)
            {
                pLogicalDevice->vkd.DestroyImage(pLogicalDevice->device, fakeImages[i], nullptr);
            }

            for (unsigned int i = 0; i < imageCount; i++)
            {
                pLogicalDevice->vkd.DestroySemaphore(pLogicalDevice->device, semaphores[i], nullptr);
                pLogicalDevice->vkd.DestroySemaphore(pLogicalDevice->device, overlaySemaphores[i], nullptr);
            }
            Logger::debug("after DestroySemaphore");

            // Destroy image views for overlay
            for (auto& view : imageViews)
            {
                pLogicalDevice->vkd.DestroyImageView(pLogicalDevice->device, view, nullptr);
            }
            imageViews.clear();

            // Note: ImGui overlay is now at device level, not destroyed here
        }
    }
} // namespace vkBasalt
