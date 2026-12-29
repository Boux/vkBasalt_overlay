#include "hud_finder/upright_copy.hpp"

#include "command_buffer.hpp"
#include "effect_blit.hpp"
#include "logger.hpp"
#include "logical_swapchain.hpp"
#include "queue.hpp"

namespace vkBasalt
{
    bool UprightCopy::prepare(const LogicalSwapchain&     swapchain,
                              const std::vector<VkImage>& targets,
                              const FrameWithoutHud&      frame,
                              uint32_t                    imageIndex,
                              PresentCommands&            commands,
                              const ColorCurve*           pCurve)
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
            place = createPlace(swapchain, targets, frame.place);

        // Doesn't start again in the same frame, because ColorCorrection needs the fence of some frames too
        if (place->pFlipFinder && !updateFlip(swapchain.pLogicalDevice, *place->pFlipFinder, pCurve))
            commands.fence = place->pFlipFinder->start();
        if (commands.fence)
            commands.commandBuffers.push_back(place->flipCommands[imageIndex]);

        return isFlipped || !place->pFlipFinder;
    }

    void UprightCopy::draw(HudCopyPlace place, uint32_t imageIndex, PresentCommands& commands) const
    {
        commands.commandBuffers.push_back(places[place]->drawCommands[isFlipped.value_or(false)][imageIndex]);
    }

    UprightCopy::Place UprightCopy::createPlace(const LogicalSwapchain& swapchain, const std::vector<VkImage>& targets, HudCopyPlace place) const
    {
        LogicalDevice*    pLogicalDevice = swapchain.pLogicalDevice;
        const VkImage     copy           = pCopy->getImage(place);
        const VkExtent2D& extent         = pCopy->spot.extent;

        Place result;
        for (bool flip : {false, true})
            result.drawCommands[flip] =
                recordEffect(pLogicalDevice, swapchain.imageCount, std::make_shared<BlitEffect>(pLogicalDevice, copy, extent, targets, flip));

        try
        {
            result.pFlipFinder  = std::make_shared<FlipFinder>(pLogicalDevice, copy, swapchain.fakeImages, extent, swapchain.format);
            result.flipCommands = recordEffect(pLogicalDevice, swapchain.imageCount, result.pFlipFinder);
        }
        catch (const std::exception& e)
        {
            Logger::err(std::string("Failed to check if the game draws upside down: ") + e.what());
        }
        return result;
    }

    bool UprightCopy::updateFlip(LogicalDevice* pLogicalDevice, FlipFinder& flipFinder, const ColorCurve* pCurve)
    {
        const std::optional<FlipFinder::Result> result = flipFinder.getResult(isFlipped, pCurve);
        if (!result)
            return false;

        if (result->isFlipped != isFlipped.value_or(false))
            Logger::info(result->isFlipped ? "the game draws its HUD upside down and turns the image around later" : "the game draws its HUD upright");
        isFlipped = result->isFlipped;
        pLogicalDevice->hudFinder->setHudShare(result->hudShare);
        return true;
    }

    void UprightCopy::destroy(LogicalDevice* pLogicalDevice)
    {
        for (std::optional<Place>& place : places)
        {
            if (!place)
                continue;

            freeCommandBuffers(pLogicalDevice, place->flipCommands);
            for (std::vector<VkCommandBuffer>& commandBuffers : place->drawCommands)
                freeCommandBuffers(pLogicalDevice, commandBuffers);
            place.reset();
        }
        pCopy = nullptr;
    }
} // namespace vkBasalt
