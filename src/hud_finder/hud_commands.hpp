#ifndef HUD_COMMANDS_HPP_INCLUDED
#define HUD_COMMANDS_HPP_INCLUDED

#include <memory>
#include <vector>

#include "hud_finder/draw_state.hpp"
#include "hud_finder/hud_copy.hpp"
#include "hud_finder/image_history.hpp"
#include "hud_finder/panel_commands.hpp"
#include "hud_finder/restarted_rendering.hpp"
#include "logical_device.hpp"
#include "vulkan_include.hpp"

namespace vkBasalt
{
    // Follows what one command buffer does to the screen-sized images, and makes the copy when the HUD starts. If there's
    // a HudCanvas, every draw of the HUD is also done on that.
    class HudCommands
    {
    public:
        void begin(VkCommandBuffer commandBuffer, LogicalDevice* pLogicalDevice, const VkCommandBufferBeginInfo& beginInfo);
        void beginRendering(const VkRenderingInfo& info);
        void beginRenderPass(const VkRenderPassBeginInfo& beginInfo, VkSubpassContents contents);
        void nextSubpass(VkSubpassContents contents);
        void endPass();  // After the pass has ended
        void executeCommands(const HudCommands& secondary);
        void transfer(VkImage destination);
        void clearImage(VkImage image);
        void beginScope();
        void endScope();

        // The game calls these for every draw. They can't have anything with a destructor in them, see callBeforeThreadExit
        void draw(DrawState& state, uint32_t vertices);
        void clearAttachments(uint32_t count, const VkClearAttachment* pAttachments);

        // After a draw. While this returns true, the same draw has to be done again, on another image. The next draw starts on
        // the image where this one ended, because changing the pass for each draw is slow.
        bool goToNextImage()
        {
            panels.endDraw();
            return isDrawnAgain && startNextPass();
        }

        const ImageHistories&                 getHistories() const { return histories; }
        const PanelCommands&                  getPanels() const { return panels; }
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
        void     beginSubpass(VkSubpassContents contents);
        DrawKind getDrawKind(DrawState& state, uint32_t vertices);
        bool     addToPanels(DrawKind kind, DrawState& state);  // Returns if it's part of the HUD
        bool     addDraw(DrawState& state, uint32_t vertices);  // Returns if it has to be done again
        void     addHistory(const std::shared_ptr<const RecordedImage>& image, bool canHaveHud, size_t coverShader);
        bool     isScreenSized(const std::shared_ptr<const RecordedImage>& image) const;
        bool     canCopyTarget() const;
        bool     canDrawOnCanvas() const { return pCopy->canDrawOnCanvas(target) && restarted.canUseCanvas(); }
        bool     canCopyBeforeHud() const;
        bool     canCopyAfterCover() const;
        bool     canCopyAfterHud() const;
        bool     canContinueCanvas() const;
        bool     startNextPass();
        void     returnToGame();  // Before everything that only the game's image can get
        void     waitForDraws();
        void     copy(HudCopyPlace place);
        void     splitPassToCopy(HudCopyPlace place);

        VkCommandBuffer                commandBuffer  = VK_NULL_HANDLE;
        LogicalDevice*                 pLogicalDevice = nullptr;
        bool                           isTracked      = false;
        VkExtent2D                     screenExtent   = {};
        std::shared_ptr<const HudCopy> pCopy;  // Null if no HUD was found yet

        // The current pass, if it only draws to one screen-sized image
        bool                      isWatching = false;
        ImageHistory              pass;
        ImageHistory              beforePass;
        std::vector<RecordedPass> subpasses;
        size_t                    subpass     = 0;
        bool                      canContinue = false;  // If the render pass can be split between or in its subpasses
        RecordedTarget            target;
        bool                      hasDepth   = false;
        bool                      canCopy    = false;  // Also means that this image has the HUD
        bool                      canSplit   = false;
        uint32_t                  openScopes = 0;  // Things that have to end in the same pass
        RestartedRendering        restarted;
        bool                      usesCanvas   = false;  // The HUD of this pass is drawn on the canvas too
        bool                      isDrawnAgain = false;  // Same for the current draw
        uint32_t                  repeats      = 0;      // How often it was already done again
        bool                      isOnCanvas   = false;  // The next draw starts on the last image of the canvas, not on the game's

        uint32_t outerScopes = 0;  // Started outside of a pass, so they can be open during any of them
        bool     isInPass    = false;

        ImageHistories histories;
        PanelCommands  panels;
    };
} // namespace vkBasalt

#endif // HUD_COMMANDS_HPP_INCLUDED
