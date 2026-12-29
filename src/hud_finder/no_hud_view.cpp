#include "hud_finder/no_hud_view.hpp"

#include "command_buffer.hpp"
#include "effect_blit.hpp"
#include "logger.hpp"
#include "logical_swapchain.hpp"
#include "queue.hpp"

namespace vkBasalt
{
    namespace
    {
        std::vector<VkCommandBuffer> recordEffect(const LogicalSwapchain& swapchain, const std::shared_ptr<Effect>& pEffect)
        {
            std::vector<VkCommandBuffer> commandBuffers = allocateCommandBuffer(swapchain.pLogicalDevice, swapchain.imageCount);
            writeCommandBuffers(swapchain.pLogicalDevice, {pEffect}, VK_NULL_HANDLE, VK_NULL_HANDLE, VK_FORMAT_UNDEFINED, commandBuffers);
            return commandBuffers;
        }

        void freeCommands(LogicalDevice* pLogicalDevice, const std::vector<VkCommandBuffer>& commandBuffers)
        {
            if (!commandBuffers.empty())
                pLogicalDevice->vkd.FreeCommandBuffers(
                    pLogicalDevice->device, pLogicalDevice->commandPool, commandBuffers.size(), commandBuffers.data());
        }
    } // namespace

    void NoHudView::show(const LogicalSwapchain& swapchain, const FrameWithoutHud& frame, uint32_t imageIndex, PresentCommands& commands)
    {
        if (pCopy != frame.pCopy)
        {
            if (pCopy)
                waitForQueue(swapchain.pLogicalDevice);
            destroy(swapchain.pLogicalDevice);
            pCopy = frame.pCopy;
        }

        std::optional<Place>& place = places[frame.place];
        if (!place)
            place = createPlace(swapchain, frame.place);

        if (place->pFlipFinder)
            updateFlip(*place->pFlipFinder);

        if (isFlipped || !place->pFlipFinder)
            commands.commandBuffers = {place->viewCommands[isFlipped.value_or(false)][imageIndex]};

        commands.fence = place->pFlipFinder ? place->pFlipFinder->start() : VK_NULL_HANDLE;
        if (commands.fence)
            commands.commandBuffers.insert(commands.commandBuffers.begin(), place->flipCommands[imageIndex]);
    }

    NoHudView::Place NoHudView::createPlace(const LogicalSwapchain& swapchain, HudCopyPlace place) const
    {
        const VkImage     copy   = pCopy->getImage(place);
        const VkExtent2D& extent = pCopy->spot.extent;

        Place result;
        for (bool flip : {false, true})
            result.viewCommands[flip] =
                recordEffect(swapchain, std::make_shared<BlitEffect>(swapchain.pLogicalDevice, copy, extent, swapchain.images, flip));

        try
        {
            result.pFlipFinder  = std::make_shared<FlipFinder>(swapchain.pLogicalDevice, copy, swapchain.fakeImages, extent, swapchain.format);
            result.flipCommands = recordEffect(swapchain, result.pFlipFinder);
        }
        catch (const std::exception& e)
        {
            Logger::err(std::string("Failed to check if the game draws upside down: ") + e.what());
        }
        return result;
    }

    void NoHudView::updateFlip(FlipFinder& flipFinder)
    {
        const std::optional<bool> wasFlipped = isFlipped;
        isFlipped                            = flipFinder.isFlipped(wasFlipped);
        if (isFlipped.value_or(false) != wasFlipped.value_or(false))
            Logger::info(*isFlipped ? "the game draws its HUD upside down and turns the image around later" : "the game draws its HUD upright");
    }

    void NoHudView::destroy(LogicalDevice* pLogicalDevice)
    {
        for (std::optional<Place>& place : places)
        {
            if (!place)
                continue;

            freeCommands(pLogicalDevice, place->flipCommands);
            for (const std::vector<VkCommandBuffer>& commandBuffers : place->viewCommands)
                freeCommands(pLogicalDevice, commandBuffers);
            place.reset();
        }
        pCopy = nullptr;
    }
} // namespace vkBasalt
