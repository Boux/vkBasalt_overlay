#ifndef FRAME_RECORDER_HPP_INCLUDED
#define FRAME_RECORDER_HPP_INCLUDED

#include <atomic>
#include <memory>
#include <mutex>
#include <optional>
#include <unordered_map>
#include <vector>

#include "frame_recorder/frame_list.hpp"
#include "frame_recorder/tracked_objects.hpp"
#include "vulkan_include.hpp"

namespace vkBasalt
{
    // Lists what the game draws in a few frames, in the order the GPU gets it
    class FrameRecorder
    {
    public:
        static constexpr size_t FRAME_COUNT = 10;

        // Stays the same until the game restarts, because games only ask for our functions when they start
        static bool isEnabled() { return enabled; }
        static void enable() { enabled = true; }

        void start();
        bool isRecording() const { return recording.load(std::memory_order_relaxed); }

        // Null until a recording is finished
        std::shared_ptr<const FrameList> getFrameList();

        void beginCommandBuffer(VkCommandBuffer commandBuffer);
        void executeCommands(VkCommandBuffer commandBuffer, uint32_t count, const VkCommandBuffer* pSecondaries);
        void beginPass(VkCommandBuffer commandBuffer, RecordedPass pass);
        void beginRenderPass(VkCommandBuffer commandBuffer, const VkRenderPassBeginInfo& beginInfo);
        void nextSubpass(VkCommandBuffer commandBuffer);
        void endPass(VkCommandBuffer commandBuffer);
        void bindPipeline(VkCommandBuffer commandBuffer, VkPipeline pipeline);
        void setDepthTest(VkCommandBuffer commandBuffer, bool enabled);
        void setDepthWrite(VkCommandBuffer commandBuffer, bool enabled);
        void draw(VkCommandBuffer commandBuffer, uint32_t vertices);
        void dispatch(VkCommandBuffer commandBuffer);
        void transfer(VkCommandBuffer commandBuffer, const char* name, VkImage source, VkImage destination);

        void submit(uint32_t count, const VkSubmitInfo* pSubmits);
        void submit(uint32_t count, const VkSubmitInfo2* pSubmits);
        void present(VkExtent2D swapchainExtent, VkFormat swapchainFormat);

        TrackedObjects objects;

    private:
        struct CommandRecord
        {
            std::vector<FrameEvent>                 events;
            bool                                    isInPass = false;  // The last event is the pass
            std::vector<RecordedPass>               subpasses;         // Of the current render pass
            size_t                                  subpass  = 0;
            std::shared_ptr<const RecordedPipeline> pipeline;
            std::optional<bool>                     depthTest;
            std::optional<bool>                     depthWrite;
        };

        CommandRecord* findRecord(VkCommandBuffer commandBuffer);
        void           addToFrame(VkCommandBuffer commandBuffer);

        static inline bool enabled = false;

        std::atomic<bool> recording = false;
        std::mutex        mutex;

        std::unordered_map<VkCommandBuffer, CommandRecord> records;
        RecordedFrame                                      currentFrame;
        std::vector<RecordedFrame>                         frames;
        uint32_t                                           skippedFrames = 0;
        std::shared_ptr<const FrameList>                   pFrameList;
    };

    extern FrameRecorder& frameRecorder;
} // namespace vkBasalt

#endif // FRAME_RECORDER_HPP_INCLUDED
