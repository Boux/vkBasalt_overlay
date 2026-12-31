#ifndef DEPTH_COMMANDS_HPP_INCLUDED
#define DEPTH_COMMANDS_HPP_INCLUDED

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include "depth_finder/depth_copy.hpp"
#include "frame_recorder/frame_list.hpp"
#include "hud_finder/draw_state.hpp"
#include "hud_finder/restarted_rendering.hpp"
#include "logical_device.hpp"
#include "vulkan_include.hpp"

namespace vkBasalt
{
    // What the command buffers have to copy that the game fills now
    struct DepthTask
    {
        std::shared_ptr<const DepthCopy> pCopy;            // Null if the world wasn't found yet
        std::array<uint32_t, 8>          imageIds = {};    // Games can take turns with a few images
        uint64_t                         minWork  = 0;     // With less than this, the world isn't finished or it's something else
    };

    // What a pass or a clear did to a depth image that could have the world
    struct DepthPass
    {
        std::shared_ptr<const RecordedImage> image;
        bool                                 isCleared = false;  // Everything that was drawn before is gone
        std::optional<float>                 clearDepth;
        uint64_t                             work = 0;   // How many vertices were drawn to the depth image
        std::optional<DepthCopyPlace>        copyPlace;  // If there's a copy from right after this pass
        bool                                 canBeRead = false;  // If we can make a copy
    };

    // Follows what one command buffer does to the depth images, and copies the one with the game's world
    class DepthCommands
    {
    public:
        void begin(VkCommandBuffer commandBuffer, LogicalDevice* pLogicalDevice, const VkCommandBufferBeginInfo& beginInfo);
        void beginRendering(const VkRenderingInfo& info);
        void beginRenderPass(const VkRenderPassBeginInfo& beginInfo, VkSubpassContents contents);
        void nextSubpass(VkSubpassContents contents);
        void endPass();  // After the pass has ended
        void executeCommands(const DepthCommands& secondary);
        void beginScope();
        void endScope();
        void clearImage(VkImage image, const VkClearDepthStencilValue& value, uint32_t rangeCount, const VkImageSubresourceRange* pRanges);

        // The game calls these for every draw. They can't have anything with a destructor in them, see callBeforeThreadExit
        void draw(DrawState& state, uint32_t vertices);
        void clearAttachments(uint32_t count, const VkClearAttachment* pAttachments, uint32_t rectCount, const VkClearRect* pRects);

        const std::vector<DepthPass>&           getPasses() const { return passes; }
        const std::shared_ptr<const DepthCopy>& getCopy() const { return task.pCopy; }

    private:
        void                          beginPass(const RecordedTarget& newTarget);
        std::optional<DepthCopyPlace> getCopyPlace() const;  // Empty if the current pass doesn't need a copy
        void                          copy(DepthCopyPlace place);
        void                          finishBeforeClear();
        bool                          canHaveWorld(const RecordedImage& image) const;
        bool                          canCopyTarget() const { return hasTarget && !isSuspended && task.pCopy && task.pCopy->fits(target); }

        VkCommandBuffer commandBuffer  = VK_NULL_HANDLE;
        LogicalDevice*  pLogicalDevice = nullptr;
        bool            isTracked      = false;
        VkExtent2D      screenExtent   = {};
        DepthTask       task;

        // The current pass
        bool                      hasTarget  = false;  // If it has a depth image that could have the world
        bool                      isCounting = false;  // If the draws go to that image
        RecordedTarget            target;
        VkImageAspectFlags        layoutAspects = 0;  // The ones that have the final layout of the target
        bool                      isSuspended   = false;
        bool                      canSplit      = false;
        uint32_t                  openScopes    = 0;  // Things that have to end in the same pass
        RestartedRendering        restarted;
        DepthPass                 pass;
        std::vector<RecordedPass> subpasses;
        size_t                    subpass     = 0;
        bool                      canContinue = false;  // If the render pass can be split in one of its subpasses

        std::vector<DepthPass> passes;
    };
} // namespace vkBasalt

#endif // DEPTH_COMMANDS_HPP_INCLUDED
