#ifndef DRAW_STATE_HPP_INCLUDED
#define DRAW_STATE_HPP_INCLUDED

#include <array>
#include <cstddef>
#include <optional>

#include "vulkan_include.hpp"

namespace vkBasalt
{
    struct PipelineTraits
    {
        size_t              fragmentShader = 0;
        bool                isOpaque       = true;
        bool                drawsColor     = true;
        std::optional<bool> depthTest;   // Empty if it's set while drawing
        std::optional<bool> depthWrite;  // Same
        std::optional<bool> stencilTest;
        std::optional<bool> canDrawAgain;
    };

    // What the next draw of a command buffer uses. The game calls these for every draw, so they can't have anything with a
    // destructor in them, see callBeforeThreadExit
    class DrawState
    {
    public:
        void bindPipeline(VkPipeline newPipeline) { pipeline = newPipeline; }
        void setDepthTest(bool enabled) { depthTest = enabled; }
        void setDepthWrite(bool enabled) { depthWrite = enabled; }
        void setStencilTest(bool enabled) { stencilTest = enabled; }
        void setStencilOp(VkStencilFaceFlags faces, VkStencilOp failOp, VkStencilOp passOp, VkStencilOp depthFailOp, VkCompareOp compareOp);

        const PipelineTraits& getTraits();
        bool                  writesDepth();          // If the pass has a depth image
        bool                  canDrawStencilAgain();  // If the pass has a stencil image

    private:
        VkPipeline          pipeline       = VK_NULL_HANDLE;
        VkPipeline          traitsPipeline = VK_NULL_HANDLE;
        PipelineTraits      traits;  // Of traitsPipeline
        std::optional<bool> depthTest;
        std::optional<bool> depthWrite;
        std::optional<bool> stencilTest;
        std::array<bool, 2> canFaceDrawAgain = {true, true};  // Front, back
    };
} // namespace vkBasalt

#endif // DRAW_STATE_HPP_INCLUDED
