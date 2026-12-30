#ifndef DEPTH_FINDER_HPP_INCLUDED
#define DEPTH_FINDER_HPP_INCLUDED

#include <atomic>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "depth_finder/depth_commands.hpp"
#include "depth_finder/depth_copy.hpp"
#include "logical_device.hpp"
#include "vulkan_include.hpp"

namespace vkBasalt
{
    // The depth of the game's world, as the GPU has it when the frame is presented
    struct DepthFrame
    {
        std::shared_ptr<const DepthCopy> pCopy;  // Null if the world wasn't found yet
        std::optional<DepthCopyPlace>    place;  // Empty if there's no copy in this frame
    };

    // Everything that was drawn to a depth image between two clears
    struct DepthSegment
    {
        std::shared_ptr<const RecordedImage> image;
        std::optional<float>                 clearDepth;
        uint64_t                             work = 0;
        std::optional<DepthCopyPlace>        copyPlace;
        bool                                 canBeRead = false;
    };

    // Finds the depth image that the game draws its world to. The next frames make a copy of it right after that, because
    // the game can clear it or use its memory for something else before the frame is finished.
    class DepthFinder
    {
    public:
        // Stays the same until the game restarts, because it needs to know how the game creates its depth images
        static bool isEnabled() { return enabled; }
        static void enable() { enabled = true; }

        explicit DepthFinder(LogicalDevice* pLogicalDevice) : pLogicalDevice(pLogicalDevice) {}

        // Does nothing while it's not active
        void setActive(bool active);
        bool isActive() const { return active.load(std::memory_order_relaxed); }

        DepthTask  getTask() const;
        VkExtent2D getScreenExtent() const;

        // If things far away have a depth of 0 and not 1
        bool isReversed() const { return reversed.load(std::memory_order_relaxed); }

        // In the order that the GPU gets them
        void       submit(VkQueue queue, uint32_t count, const VkSubmitInfo* pSubmits);
        void       submit(VkQueue queue, uint32_t count, const VkSubmitInfo2* pSubmits);
        DepthFrame present(VkExtent2D swapchainExtent);

        std::string getStatus() const;

    private:
        static constexpr uint32_t STATUS_FRAME_COUNT = 60;

        struct Status
        {
            std::shared_ptr<const RecordedImage> image;
            bool                                 canBeRead    = false;
            uint32_t                             frames       = 0;
            uint32_t                             copiedFrames = 0;
            uint32_t                             copies       = 0;
        };

        void                        addToFrame(VkCommandBuffer commandBuffer);
        std::vector<DepthSegment>   getSegments() const;
        std::optional<DepthSegment> findWorld(const std::vector<DepthSegment>& segments) const;
        bool                        isWorldImage(const RecordedImage& image) const;
        void                        updateTask(const DepthSegment& world, const std::vector<DepthSegment>& segments);
        void                        createCopy(const RecordedImage& image);
        void                        updateDirection(const DepthSegment& world);
        void                        updateStatus(const std::optional<DepthSegment>& world);

        static inline bool enabled = false;

        LogicalDevice*     pLogicalDevice;
        std::atomic<bool>  active   = false;
        std::atomic<bool>  reversed = true;  // Like most games of the last years
        mutable std::mutex mutex;

        VkExtent2D             screenExtent = {};
        std::vector<DepthPass> frame;

        DepthTask                            task;  // For the command buffers that the game starts to fill now
        size_t                               nextImageId = 0;
        std::shared_ptr<const RecordedImage> newImage;
        uint32_t                             newImageFrames     = 0;
        uint32_t                             newDirectionFrames = 0;
        bool                                 hasFailed          = false;  // Until it's turned off and on again

        Status currentStatus;
        Status lastStatus;
    };
} // namespace vkBasalt

#endif // DEPTH_FINDER_HPP_INCLUDED
