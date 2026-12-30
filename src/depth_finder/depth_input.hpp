#ifndef DEPTH_INPUT_HPP_INCLUDED
#define DEPTH_INPUT_HPP_INCLUDED

#include <memory>
#include <vector>

#include "depth_finder/depth_finder.hpp"
#include "logical_device.hpp"
#include "vulkan_include.hpp"

namespace vkBasalt
{
    struct PresentCommands;

    // What the effects of a swapchain read as the depth of the game
    class DepthInput
    {
    public:
        // The GPU has to be done with the old one, and the effects have to be recorded again after this
        void setCopy(LogicalDevice* pLogicalDevice, std::shared_ptr<const DepthCopy> pNewCopy);

        const std::shared_ptr<const DepthCopy>& getCopy() const { return pCopy; }
        VkImageView                             getView() const { return pCopy ? pCopy->getView() : VK_NULL_HANDLE; }

        // Adds the commands that have to run before the effects
        void draw(const DepthFrame& frame, bool isReversed, PresentCommands& commands);

        // The GPU has to be done with it
        void destroy(LogicalDevice* pLogicalDevice);

    private:
        enum Command
        {
            MOVE,
            CLEAR_TO_0,
            CLEAR_TO_1,
            COMMAND_COUNT,
        };

        // Until then, the effects read the depth of an earlier frame. Games can present more often than they draw the world.
        static constexpr uint32_t FRAMES_BEFORE_CLEAR = 10;

        std::shared_ptr<const DepthCopy> pCopy;
        std::vector<VkCommandBuffer>     commandBuffers;  // One for each Command
        uint32_t                         missedFrames = 0;
        bool                             isCleared    = false;
    };
} // namespace vkBasalt

#endif // DEPTH_INPUT_HPP_INCLUDED
