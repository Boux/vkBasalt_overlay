#ifndef DEPTH_COPY_HPP_INCLUDED
#define DEPTH_COPY_HPP_INCLUDED

#include <vector>

#include "frame_recorder/frame_list.hpp"
#include "logical_device.hpp"
#include "vulkan_include.hpp"

namespace vkBasalt
{
    // Both are made at the end of a pass that draws the world
    enum DepthCopyPlace
    {
        FROM_START,   // The command buffer has everything that was drawn since the depth was cleared
        FROM_MIDDLE,  // An earlier command buffer started. This one doesn't know yet if it's the world, so it can't replace the other copy
        DEPTH_COPY_PLACE_COUNT,
    };

    // Images that get a copy of the depth of the game's world. Command buffers of the game keep a reference to it, so it's
    // only destroyed when the GPU doesn't need it anymore.
    class DepthCopy
    {
    public:
        // Throws if there's not enough memory
        DepthCopy(LogicalDevice* pLogicalDevice, VkExtent2D extent, VkFormat format);
        DepthCopy(const DepthCopy&) = delete;
        ~DepthCopy();

        static bool canRead(const RecordedTarget& target);
        bool        fits(const RecordedTarget& target) const { return canRead(target) && hasShapeOf(*target.image); }
        bool        hasShapeOf(const RecordedImage& image) const;

        // Outside of a pass. The image is in the final layout of the target before and after this. The aspects are the ones
        // that have this layout.
        void record(VkCommandBuffer commandBuffer, const RecordedTarget& source, VkImageAspectFlags layoutAspects, DepthCopyPlace place) const;

        // These replace the copy that the effects read
        void recordMove(VkCommandBuffer commandBuffer) const;  // With the one from FROM_MIDDLE
        void recordClear(VkCommandBuffer commandBuffer, float depth) const;

        VkImageView getView() const { return views[FROM_START]; }  // In SHADER_READ_ONLY_OPTIMAL

    private:
        // How our images are written
        struct Writing
        {
            VkPipelineStageFlags stage;
            VkAccessFlags        access;
            VkImageLayout        layout;
        };
        static const Writing TRANSFER;
        static const Writing RESOLVE;

        VkImageMemoryBarrier getBarrier(DepthCopyPlace place) const;
        void                 startWriting(VkCommandBuffer commandBuffer, DepthCopyPlace place, const Writing& writing) const;
        void                 stopWriting(VkCommandBuffer commandBuffer, DepthCopyPlace place, const Writing& writing) const;
        void                 copyFrom(VkCommandBuffer commandBuffer, VkImage source, VkImageLayout layout, uint32_t layer, DepthCopyPlace place) const;
        void                 resolveFrom(VkCommandBuffer commandBuffer, const RecordedTarget& source, DepthCopyPlace place) const;

        LogicalDevice*           pLogicalDevice;
        VkExtent2D               extent;
        VkFormat                 format;
        std::vector<VkImage>     images;
        VkDeviceMemory           memory;
        std::vector<VkImageView> views;
    };
} // namespace vkBasalt

#endif // DEPTH_COPY_HPP_INCLUDED
