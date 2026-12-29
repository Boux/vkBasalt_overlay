#ifndef FLIP_FINDER_HPP_INCLUDED
#define FLIP_FINDER_HPP_INCLUDED

#include <optional>
#include <vector>

#include "hud_finder/image_comparison.hpp"
#include "logical_device.hpp"
#include "vulkan_include.hpp"

namespace vkBasalt
{
    struct ColorCurve;

    // Unity games can draw upside down and only turn the image around after the HUD. This compares the copy without the HUD
    // with the finished image to find out.
    class FlipFinder : public ImageComparison
    {
    public:
        // The copy has to be in TRANSFER_SRC_OPTIMAL. Throws if there's not enough memory
        FlipFinder(LogicalDevice*       pLogicalDevice,
                   VkImage              copy,
                   std::vector<VkImage> finishedImages,
                   VkExtent2D           imageExtent,
                   VkFormat             swapchainFormat);

        struct Result
        {
            bool  isFlipped;  // The last answer if the new one isn't clear
            float hudShare;   // How much of the screen changed after the copy, from 0 to 1
        };

        // Null if there's nothing new. The curve is what the game does to the colors after the copy, or null if it does nothing
        std::optional<Result> getResult(std::optional<bool> lastAnswer, const ColorCurve* pCurve);
    };
} // namespace vkBasalt

#endif // FLIP_FINDER_HPP_INCLUDED
