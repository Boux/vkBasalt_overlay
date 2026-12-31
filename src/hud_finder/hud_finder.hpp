#ifndef HUD_FINDER_HPP_INCLUDED
#define HUD_FINDER_HPP_INCLUDED

#include <atomic>
#include <memory>
#include <mutex>
#include <optional>
#include <string>

#include "hud_finder/hud_copy.hpp"
#include "hud_finder/image_history.hpp"
#include "hud_finder/panel_finder.hpp"
#include "logical_device.hpp"
#include "vulkan_include.hpp"

namespace vkBasalt
{
    // The game's image without its HUD, as the GPU has it when the frame is presented
    struct FrameWithoutHud
    {
        std::shared_ptr<const HudCopy> pCopy;  // Null if there is none in this frame
        HudCopyPlace                   place = BEFORE_HUD;
        bool                           isOnCanvas = false;  // If the canvas of the copy has the whole HUD of this frame
        bool                           isCopiedAfterHud = false;  // If the copy also has the small image with the HUD
    };

    // What the game does to the colors of the whole image after it has drawn the HUD
    enum class ColorChangeState
    {
        None,
        Known,
        Unclear,
    };

    // Finds where the game starts to draw its HUD. The next frames make a copy of the image at that place.
    class HudFinder
    {
    public:
        explicit HudFinder(LogicalDevice* pLogicalDevice) : pLogicalDevice(pLogicalDevice), panelFinder(pLogicalDevice) {}

        // Does nothing while it's not active
        void setActive(bool active, bool needsCanvas, bool needsColorChange);
        bool isActive() const { return active.load(std::memory_order_relaxed); }

        std::shared_ptr<const HudCopy> getCopy() const;
        VkExtent2D                     getScreenExtent() const;
        KnownPanels                    getKnownPanels() const;
        PanelFinder&                   getPanelFinder() { return panelFinder; }  // For its queries, the rest needs the mutex

        // In the order that the GPU gets them
        void            submit(VkQueue queue, uint32_t count, const VkSubmitInfo* pSubmits);
        void            submit(VkQueue queue, uint32_t count, const VkSubmitInfo2* pSubmits);
        // The input is null if no effect reads the image without the HUD
        FrameWithoutHud present(VkExtent2D swapchainExtent, VkFormat swapchainFormat, std::shared_ptr<const MaskedInput> pNewMaskedInput);

        // For the status
        void        setHudShare(float share);  // How much of the screen the HUD covers
        void        setColorChange(ColorChangeState state);
        std::string getStatus() const;

    private:
        static constexpr uint32_t STATUS_FRAME_COUNT = 60;

        struct Frame
        {
            ImageHistories                 histories;
            std::shared_ptr<const HudCopy> pCopy;  // The one that the histories are about
            std::vector<HudImageEvent>     events;
        };

        struct Status
        {
            std::optional<ImageHistory> hud;
            uint32_t                    frames = 0;
            uint32_t                    huds   = 0;
            uint32_t                    copies = 0;
            uint32_t                    canvases = 0;
        };

        void            addToFrame(VkCommandBuffer commandBuffer);
        FrameWithoutHud findCopy(const Frame& lastFrame, const ImageHistory& hud) const;
        void            updateCopy(const ImageHistory& hud, const FrameWithoutHud& result, VkFormat swapchainFormat);
        void            updateStatus(const std::optional<ImageHistory>& hud, const FrameWithoutHud& result);

        bool                             wantsCanvas() const { return needsCanvas && !hasCanvasFailed; }
        std::unique_ptr<const HudCanvas> createCanvas(const HudSpot& spot);
        bool                             wantsCopyAfterHud(const HudSpot& spot, VkFormat swapchainFormat) const;

        // Null if it can't be copied to directly
        std::shared_ptr<const MaskedInput> getMaskedInput(const HudSpot& spot) const;

        LogicalDevice*     pLogicalDevice;
        std::atomic<bool>  active = false;
        mutable std::mutex mutex;

        VkExtent2D                     screenExtent = {};
        PanelFinder                    panelFinder;
        Frame                          frame;
        std::shared_ptr<HudCopy>       pCopy;  // For the command buffers that the game starts to fill now
        HudSpot                        newSpot;
        uint32_t                       newSpotFrames = 0;
        bool                           hasFailed     = false;  // Until it's turned off and on again

        std::shared_ptr<const MaskedInput> pMaskedInput;

        bool     needsCanvas        = false;
        bool     hasCanvasFailed    = false;  // Until the HUD changes, or it's turned off and on again
        uint32_t missedCanvasFrames = 0;
        bool     needsColorChange   = false;

        Status currentStatus;
        Status lastStatus;

        std::optional<float> hudShare;
        ColorChangeState     colorChange = ColorChangeState::None;
    };
} // namespace vkBasalt

#endif // HUD_FINDER_HPP_INCLUDED
