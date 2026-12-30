#ifndef HUD_COPY_HPP_INCLUDED
#define HUD_COPY_HPP_INCLUDED

#include <array>
#include <atomic>
#include <memory>
#include <vector>

#include "hud_finder/hud_canvas.hpp"
#include "hud_finder/image_history.hpp"
#include "hud_finder/masked_input.hpp"
#include "logical_device.hpp"
#include "vulkan_include.hpp"

namespace vkBasalt
{
    // How to recognize the start of the HUD in the next frames
    struct HudSpot
    {
        size_t     coverShader = 0;
        VkExtent2D extent      = {};
        VkFormat   format      = VK_FORMAT_UNDEFINED;
        VkFormat   hudFormat   = VK_FORMAT_UNDEFINED;

        static HudSpot get(const ImageHistory& history);
        bool           isIn(const RecordedImage& image) const;
        bool           operator==(const HudSpot& other) const;
    };

    // If the copy has the same colors as the game's image when it's shown with this swapchain
    bool canCopyColors(VkFormat format, VkFormat swapchainFormat);

    // Images that get a copy of the game's image without its HUD, and one with it. Command buffers of the game keep a
    // reference to it, so it's only destroyed when the GPU doesn't need it anymore.
    class HudCopy
    {
    public:
        static constexpr uint32_t SMALL_SIZE = 64;  // Width and height of SMALL_AFTER_HUD, which is always RGBA8

        // AFTER_HUD also adds SMALL_AFTER_HUD. The canvas is optional, and so is the input: without it, the copies are in other
        // images that the effects can't read. Throws if there's not enough memory.
        HudCopy(LogicalDevice*                     pLogicalDevice,
                const HudSpot&                     spot,
                const std::vector<HudCopyPlace>&   places,
                VkFormat                           swapchainFormat,
                std::unique_ptr<const HudCanvas>   pCanvas,
                std::shared_ptr<const MaskedInput> pMaskedInput);
        HudCopy(const HudCopy&) = delete;
        ~HudCopy();

        // Outside of a pass. The layout is what the image has before and after this. Also clears the canvas if the HUD comes next
        void record(VkCommandBuffer commandBuffer, const RecordedTarget& source, VkImageLayout layout, HudCopyPlace place) const;

        bool             hasPlace(HudCopyPlace place) const { return images[place]; }
        VkImage          getImage(HudCopyPlace place) const { return images[place]; }  // Always in TRANSFER_SRC_OPTIMAL
        VkFormat         getFormat(HudCopyPlace place) const { return isInMaskedInput(place) ? pMaskedInput->format : format; }
        const HudCanvas* getCanvas() const { return pCanvas.get(); }
        bool             canDrawOnCanvas(const RecordedTarget& target) const { return pCanvas && pCanvas->format == target.viewFormat; }

        const std::shared_ptr<const MaskedInput>& getMaskedInput() const { return pMaskedInput; }

        // The canvas can't be used by other command buffers before the GPU got the first one that clears it
        void setCanvasCleared() { isCanvasCleared = true; }
        bool hasClearedCanvas() const { return isCanvasCleared; }

        // While the game changes the colors after the HUD. Otherwise, the small copy is enough
        void setNeedsFullCopy(bool needsFullCopy) { isFullCopyNeeded = needsFullCopy; }
        bool needsFullCopy() const { return isFullCopyNeeded.load(std::memory_order_relaxed); }

        // Games often draw other images with the same shader, but the HUD is always on the same few
        void addHudImage(const RecordedImage& image);
        bool isHudImage(const RecordedImage& image) const;

        const HudSpot spot;

    private:
        void createSmallImage();
        void destroyImages();
        void copyColors(VkCommandBuffer commandBuffer, const RecordedTarget& source, VkImageLayout sourceLayout, HudCopyPlace place) const;
        bool isInMaskedInput(HudCopyPlace place) const { return pMaskedInput && isWithoutHud(place); }

        LogicalDevice*                            pLogicalDevice;
        const VkFormat                            format;  // Of our own images
        std::array<VkImage, HUD_COPY_PLACE_COUNT> images = {};  // Null for places that aren't copied
        std::vector<VkImage>                      ownImages;
        VkDeviceMemory                            memory      = VK_NULL_HANDLE;
        VkDeviceMemory                            smallMemory = VK_NULL_HANDLE;

        std::unique_ptr<const HudCanvas>   pCanvas;
        std::shared_ptr<const MaskedInput> pMaskedInput;
        std::atomic<bool>                  isCanvasCleared  = false;
        std::atomic<bool>                  isFullCopyNeeded = false;

        std::array<std::atomic<uint32_t>, 8> hudImageIds     = {};
        size_t                               nextHudImageId = 0;
    };
} // namespace vkBasalt

#endif // HUD_COPY_HPP_INCLUDED
