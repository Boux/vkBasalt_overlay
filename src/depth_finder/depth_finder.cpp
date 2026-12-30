#include "depth_finder/depth_finder.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

#include "hud_finder/command_buffers.hpp"
#include "logger.hpp"

namespace vkBasalt
{
    namespace
    {
        using scoped_lock = std::lock_guard<std::mutex>;

        // Menus and loading screens can look different for a moment
        constexpr uint32_t FRAMES_BEFORE_CHANGE = 3;

        // Longer, because all effects have to be loaded again
        constexpr uint32_t FRAMES_BEFORE_DIRECTION_CHANGE = 30;

        bool hasSameShape(const RecordedImage& a, const RecordedImage& b)
        {
            return a.format == b.format && a.extent.width == b.extent.width && a.extent.height == b.extent.height;
        }
    } // namespace

    void DepthFinder::setActive(bool newActive)
    {
        scoped_lock l(mutex);
        hasFailed &= newActive;
        newActive &= !hasFailed;
        if (newActive == active)
            return;

        active = newActive;
        if (active)
            return;

        frame.clear();
        task               = {};
        newImage           = nullptr;
        newImageFrames     = 0;
        newDirectionFrames = 0;
        currentStatus      = {};
        lastStatus         = {};
    }

    DepthTask DepthFinder::getTask() const
    {
        scoped_lock l(mutex);
        return task;
    }

    VkExtent2D DepthFinder::getScreenExtent() const
    {
        scoped_lock l(mutex);
        return screenExtent;
    }

    void DepthFinder::submit(VkQueue queue, uint32_t count, const VkSubmitInfo* pSubmits)
    {
        // Our own work is on this queue, so the copies are only finished in time if they are too
        if (!isActive() || queue != pLogicalDevice->queue)
            return;

        scoped_lock l(mutex);
        for (const VkSubmitInfo* pSubmit = pSubmits; pSubmit != pSubmits + count; pSubmit++)
            std::for_each_n(pSubmit->pCommandBuffers, pSubmit->commandBufferCount, [&](VkCommandBuffer commandBuffer) { addToFrame(commandBuffer); });
    }

    void DepthFinder::submit(VkQueue queue, uint32_t count, const VkSubmitInfo2* pSubmits)
    {
        if (!isActive() || queue != pLogicalDevice->queue)
            return;

        scoped_lock l(mutex);
        for (const VkSubmitInfo2* pSubmit = pSubmits; pSubmit != pSubmits + count; pSubmit++)
            std::for_each_n(pSubmit->pCommandBufferInfos, pSubmit->commandBufferInfoCount, [&](const auto& info) { addToFrame(info.commandBuffer); });
    }

    void DepthFinder::addToFrame(VkCommandBuffer commandBuffer)
    {
        const DepthCommands& commands = getTrackedCommandBuffer(commandBuffer).depthCommands;
        for (DepthPass pass : commands.getPasses())
        {
            if (commands.getCopy() != task.pCopy)
                pass.copyPlace = std::nullopt;
            frame.push_back(std::move(pass));
        }
    }

    DepthFrame DepthFinder::present(VkExtent2D swapchainExtent)
    {
        if (!isActive())
            return {};

        scoped_lock l(mutex);
        screenExtent = swapchainExtent;

        const std::vector<DepthSegment>   segments = getSegments();
        const std::optional<DepthSegment> world    = findWorld(segments);
        updateStatus(world);
        frame.clear();

        const std::shared_ptr<const DepthCopy> pLastCopy = task.pCopy;
        if (world)
        {
            updateTask(*world, segments);
            updateDirection(*world);
        }
        return {task.pCopy, world && task.pCopy == pLastCopy ? world->copyPlace : std::nullopt};
    }

    std::vector<DepthSegment> DepthFinder::getSegments() const
    {
        std::vector<DepthSegment> segments;
        for (auto pass = frame.begin(); pass != frame.end(); ++pass)
        {
            auto segment = std::find_if(segments.rbegin(), segments.rend(), [&](const auto& segment) { return segment.image == pass->image; });
            if (pass->isCleared || segment == segments.rend())
            {
                segments.push_back({pass->image, pass->clearDepth, 0, std::nullopt});
                segment = segments.rbegin();
            }
            segment->work += pass->work;
            segment->canBeRead |= pass->canBeRead;

            const auto isReplacing = [&](const DepthPass& later) { return later.copyPlace == pass->copyPlace; };
            if (pass->copyPlace && std::none_of(pass + 1, frame.end(), isReplacing))
                segment->copyPlace = pass->copyPlace;
        }
        return segments;
    }

    std::optional<DepthSegment> DepthFinder::findWorld(const std::vector<DepthSegment>& segments) const
    {
        // Prefers the image from the last frames, so that it doesn't change all the time if there's another one with about as much work
        const auto getRank  = [&](const DepthSegment& segment) { return segment.work * (isWorldImage(*segment.image) ? 3 : 2); };
        const auto heaviest = std::max_element(segments.begin(), segments.end(), [&](const auto& a, const auto& b) { return getRank(a) < getRank(b); });
        if (heaviest == segments.end() || !heaviest->work)
            return std::nullopt;

        // Has to be the same rule as in DepthCommands::getCopyPlace. If a game draws its world twice, for example for a mirror, the last one is the screen
        return *std::find_if(segments.rbegin(), segments.rend(), [&](const DepthSegment& segment) {
            return segment.image == heaviest->image && segment.work >= heaviest->work / 2;
        });
    }

    bool DepthFinder::isWorldImage(const RecordedImage& image) const
    {
        return std::find(task.imageIds.begin(), task.imageIds.end(), image.id) != task.imageIds.end();
    }

    void DepthFinder::updateTask(const DepthSegment& world, const std::vector<DepthSegment>& segments)
    {
        if (!world.canBeRead)
            return;

        newImageFrames = newImage && hasSameShape(*newImage, *world.image) ? newImageFrames + 1 : 0;
        newImage       = world.image;

        if (!task.pCopy || !task.pCopy->hasShapeOf(*world.image))
        {
            if (newImageFrames < FRAMES_BEFORE_CHANGE)
                return;
            createCopy(*world.image);
        }

        for (const DepthSegment& segment : segments)
        {
            if (segment.work && segment.image != world.image)
                std::replace(task.imageIds.begin(), task.imageIds.end(), segment.image->id, 0u);
        }
        if (!isWorldImage(*world.image))
            task.imageIds[nextImageId++ % task.imageIds.size()] = world.image->id;
        task.minWork = world.work / 2;
    }

    void DepthFinder::createCopy(const RecordedImage& image)
    {
        Logger::info("found the depth of the world: " + describe(image));
        task = {};
        try
        {
            task.pCopy = std::make_shared<DepthCopy>(pLogicalDevice, image.extent, image.format);
        }
        catch (const std::exception& e)
        {
            Logger::err(std::string("Failed to create the images for the depth: ") + e.what());
            active    = false;
            hasFailed = true;
        }
    }

    void DepthFinder::updateDirection(const DepthSegment& world)
    {
        const bool isKnown = world.clearDepth == 0.0f || world.clearDepth == 1.0f;
        if (!isKnown || (world.clearDepth == 0.0f) == reversed)
        {
            newDirectionFrames = 0;
            return;
        }
        if (++newDirectionFrames < FRAMES_BEFORE_DIRECTION_CHANGE)
            return;

        reversed           = !reversed;
        newDirectionFrames = 0;
        Logger::info(reversed ? "the game's depth is reversed" : "the game's depth isn't reversed");
    }

    void DepthFinder::updateStatus(const std::optional<DepthSegment>& world)
    {
        if (world)
        {
            currentStatus.image     = world->image;
            currentStatus.canBeRead = world->canBeRead;
        }
        currentStatus.copiedFrames += world && world->copyPlace;
        currentStatus.copies += std::count_if(frame.begin(), frame.end(), [](const DepthPass& pass) { return pass.copyPlace.has_value(); });
        if (++currentStatus.frames == STATUS_FRAME_COUNT)
            lastStatus = std::exchange(currentStatus, {});
    }

    std::string DepthFinder::getStatus() const
    {
        scoped_lock l(mutex);
        if (!lastStatus.frames)
            return "Looking for the depth of the world...";
        if (!lastStatus.image)
            return "No depth found.";

        const std::string name = "Depth: " + describe(*lastStatus.image) + ".\n";
        if (!lastStatus.canBeRead && lastStatus.image->isMultisampled)
            return name + "The game uses anti-aliasing (MSAA) for it. Depth Capture can't read that in this game, so turn it off in the game.";
        if (!lastStatus.canBeRead)
            return name + "The game doesn't allow copies of this image.";

        return name + "Copied in " + std::to_string(lastStatus.copiedFrames) + " of the last " + std::to_string(lastStatus.frames) + " frames, "
               + std::to_string(std::lround((float) lastStatus.copies / lastStatus.frames)) + " per frame.\n"
               + (reversed ? "It's reversed: far away is 0." : "It's not reversed: far away is 1.");
    }
} // namespace vkBasalt
