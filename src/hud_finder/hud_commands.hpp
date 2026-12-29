#ifndef HUD_COMMANDS_HPP_INCLUDED
#define HUD_COMMANDS_HPP_INCLUDED

#include <array>
#include <memory>
#include <optional>
#include <vector>

#include "hud_finder/hud_copy.hpp"
#include "hud_finder/image_history.hpp"
#include "hud_finder/restarted_rendering.hpp"
#include "logical_device.hpp"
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

    // Follows what one command buffer does to the screen-sized images, and makes the copy when the HUD starts. If there's
    // a HudCanvas, every draw of the HUD is also done on that.
    class HudCommands
    {
    public:
        void begin(VkCommandBuffer commandBuffer, LogicalDevice* pLogicalDevice, const VkCommandBufferBeginInfo& beginInfo);
        void beginRendering(const VkRenderingInfo& info);
        void beginRenderPass(const VkRenderPassBeginInfo& beginInfo);
        void nextSubpass();
        void endPass();  // After the pass has ended
        void executeCommands(const HudCommands& secondary);
        void transfer(VkImage destination);
        void clearImage(VkImage image);
        void beginScope();
        void endScope();

        // The game calls these for every draw. They can't have anything with a destructor in them, see callBeforeThreadExit
        void bindPipeline(VkPipeline newPipeline) { pipeline = newPipeline; }
        void setDepthTest(bool enabled) { depthTest = enabled; }
        void setDepthWrite(bool enabled) { depthWrite = enabled; }
        void setStencilTest(bool enabled) { stencilTest = enabled; }
        void setStencilOp(VkStencilFaceFlags faces, VkStencilOp failOp, VkStencilOp passOp, VkStencilOp depthFailOp, VkCompareOp compareOp);
        void draw(uint32_t vertices);
        void clearAttachments(uint32_t count, const VkClearAttachment* pAttachments);

        // After a draw. While this returns true, the same draw has to be done again. It then goes to one of the images of
        // the canvas, and the game's pass only continues after the last one.
        bool goToNextImage() { return isDrawnAgain && startNextPass(); }

        const ImageHistories&                 getHistories() const { return histories; }
        const std::shared_ptr<const HudCopy>& getCopy() const { return pCopy; }

    private:
        enum class DrawKind
        {
            Cover,
            Hud,
            Other,
            Nothing,
        };

        void     beginPass(const RecordedPass& newPass);
        DrawKind getDrawKind(uint32_t vertices);
        void     addHistory(const std::shared_ptr<const RecordedImage>& image, bool canHaveHud, size_t coverShader);
        bool     isScreenSized(const std::shared_ptr<const RecordedImage>& image) const;
        bool     canCopyBeforeHud() const;
        bool     canCopyAfterCover() const;
        bool     canCopyAfterHud() const;
        bool     canContinueCanvas() const;
        bool     canDrawAgain() const;
        bool     startNextPass();
        void     waitForDraws();
        void     beginRestarted(VkImageView canvasView);
        void     endRestarted();
        void     copy(HudCopyPlace place);
        void     splitPassToCopy(HudCopyPlace place);

        VkCommandBuffer                commandBuffer  = VK_NULL_HANDLE;
        LogicalDevice*                 pLogicalDevice = nullptr;
        bool                           isTracked      = false;
        VkExtent2D                     screenExtent   = {};
        std::shared_ptr<const HudCopy> pCopy;  // Null if no HUD was found yet

        VkPipeline          pipeline       = VK_NULL_HANDLE;
        VkPipeline          traitsPipeline = VK_NULL_HANDLE;
        PipelineTraits      traits;  // Of traitsPipeline
        std::optional<bool> depthTest;
        std::optional<bool> depthWrite;
        std::optional<bool> stencilTest;
        std::array<bool, 2> canFaceDrawAgain = {true, true};  // Front, back

        // The current pass, if it only draws to one screen-sized image
        bool                      isWatching = false;
        ImageHistory              pass;
        ImageHistory              beforePass;
        std::vector<RecordedPass> subpasses;
        size_t                    subpass    = 0;
        RecordedTarget            target;
        VkImageLayout             layout     = VK_IMAGE_LAYOUT_UNDEFINED;
        bool                      hasDepth   = false;
        bool                      canCopy    = false;  // Also means that this image has the HUD
        bool                      canSplit   = false;
        uint32_t                  openScopes = 0;  // Things that have to end in the same pass
        RestartedRendering        restarted;
        bool                      usesCanvas   = false;  // The HUD of this pass is drawn on the canvas too
        bool                      isDrawnAgain = false;  // Same for the current draw
        uint32_t                  canvasImage  = 0;      // The next one that it's drawn to

        uint32_t outerScopes = 0;  // Started outside of a pass, so they can be open during any of them
        bool     isInPass    = false;

        ImageHistories histories;
    };
} // namespace vkBasalt

#endif // HUD_COMMANDS_HPP_INCLUDED
