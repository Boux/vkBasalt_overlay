#ifndef HUD_COPY_HPP_INCLUDED
#define HUD_COPY_HPP_INCLUDED

#include <array>
#include <atomic>
#include <vector>

#include "hud_finder/image_history.hpp"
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

        static HudSpot get(const ImageHistory& history);
        bool           isIn(const RecordedImage& image) const;
        bool           operator==(const HudSpot& other) const;
    };

    // Images that get a copy of the game's image without its HUD. Command buffers of the game keep a reference to it,
    // so it's only destroyed when the GPU doesn't need it anymore.
    class HudCopy
    {
    public:
        // Throws if there's not enough memory
        HudCopy(LogicalDevice* pLogicalDevice, const HudSpot& spot, uint32_t placeCount, VkFormat swapchainFormat);
        HudCopy(const HudCopy&) = delete;
        ~HudCopy();

        // Outside of a pass. The layout is what the image has before and after this
        void record(VkCommandBuffer commandBuffer, const RecordedTarget& source, VkImageLayout layout, HudCopyPlace place) const;

        bool    hasPlace(HudCopyPlace place) const { return place < images.size(); }
        VkImage getImage(HudCopyPlace place) const { return images[place]; }  // Always in TRANSFER_SRC_OPTIMAL

        // Games often draw other images with the same shader, but the HUD is always on the same few
        void addHudImage(const RecordedImage& image);
        bool isHudImage(const RecordedImage& image) const;

        const HudSpot spot;

    private:
        LogicalDevice*       pLogicalDevice;
        std::vector<VkImage> images;  // One for each place
        VkDeviceMemory       memory;

        std::array<std::atomic<uint32_t>, 8> hudImageIds     = {};
        size_t                               nextHudImageId = 0;
    };
} // namespace vkBasalt

#endif // HUD_COPY_HPP_INCLUDED
