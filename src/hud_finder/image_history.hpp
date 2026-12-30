#ifndef IMAGE_HISTORY_HPP_INCLUDED
#define IMAGE_HISTORY_HPP_INCLUDED

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

#include "frame_recorder/frame_list.hpp"

namespace vkBasalt
{
    // Used as the shader of images that a copy, blit or resolve covered
    constexpr size_t COVERED_BY_TRANSFER = 1;

    enum HudCopyPlace
    {
        BEFORE_HUD,       // In the middle of a pass
        AFTER_COVER,      // At the end of a pass. DXVK can start a new command buffer at any time, also right before the HUD
        AFTER_HUD,        // At the end of every pass with HUD, but only while the game changes the colors later
        SMALL_AFTER_HUD,  // The same place, always, to find out if the game does that
        HUD_COPY_PLACE_COUNT,
    };

    constexpr bool isWithoutHud(HudCopyPlace place)
    {
        return place == BEFORE_HUD || place == AFTER_COVER;
    }

    // Counts the copies to each of the HudCopy images, or tells which one of them it was, starting at 1
    using HudCopyNumbers = std::array<uint32_t, HUD_COPY_PLACE_COUNT>;

    // What a pass, command buffer or frame did to an image. The HUD is drawn on top of something that covers the whole
    // image, usually a full-screen draw that applies the last effects of the game.
    struct ImageHistory
    {
        std::shared_ptr<const RecordedImage> image;

        bool           isCovered   = false;  // Everything that was drawn before is gone
        bool           canHaveHud  = true;   // False if something else was drawn since then
        size_t         coverShader = 0;      // 0 if we didn't see what covered it, for example a compute shader
        uint32_t       hudDraws    = 0;
        uint32_t       canvasDraws = 0;  // How many of them were also drawn on the HudCanvas
        VkFormat       hudFormat   = VK_FORMAT_UNDEFINED;  // The one that the HUD is drawn with
        uint32_t       hudOrder    = 0;  // Higher if the HUD started later than on other images
        HudCopyNumbers copies      = {};
    };

    // What a command buffer or frame did to all of its screen-sized images
    class ImageHistories
    {
    public:
        // These add what happened later
        void add(const ImageHistory& later);
        void add(const ImageHistories& later);

        // Starts a new history if there is none for the image
        ImageHistory find(const std::shared_ptr<const RecordedImage>& image) const;

        uint32_t                         startHud() { return ++hudCount; }  // Returns the hudOrder
        uint32_t                         addCopy(HudCopyPlace place);
        void                             addCanvasDraw() { canvasDraws++; }
        bool                             isLastCopy(HudCopyPlace place, uint32_t number) const { return number && number == copyCounts[place]; }
        bool                             isCopiedWithoutHud(const ImageHistory& hud) const;
        bool                             isOnCanvas(const ImageHistory& hud) const;  // If the canvas has this HUD and nothing else
        bool                             hasCopiesWithoutHud() const;
        void                             forgetCopies();
        const std::vector<ImageHistory>& getAll() const { return histories; }

    private:
        std::vector<ImageHistory> histories;
        uint32_t                  hudCount    = 0;
        HudCopyNumbers            copyCounts  = {};
        uint32_t                  canvasDraws = 0;  // Since the last copy without the HUD, which also clears the canvas
    };

    void addToHistory(ImageHistory& history, const ImageHistory& later);
} // namespace vkBasalt

#endif // IMAGE_HISTORY_HPP_INCLUDED
