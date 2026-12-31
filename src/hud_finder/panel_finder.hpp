#ifndef PANEL_FINDER_HPP_INCLUDED
#define PANEL_FINDER_HPP_INCLUDED

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <deque>
#include <vector>

#include "logical_device.hpp"
#include "vulkan_include.hpp"

namespace vkBasalt
{
    // What was drawn to an image with the HUD, without the details
    struct HudImageEvent
    {
        enum class Kind
        {
            Start,    // Nothing that was drawn earlier can be the HUD
            Cover,    // An opaque rectangle of any size, or a copy
            Blended,
        };

        static constexpr uint32_t NOT_MEASURED = UINT32_MAX;

        bool isMeasured() const { return query != NOT_MEASURED; }

        Kind     kind    = Kind::Start;
        uint32_t imageId = 0;
        size_t   shader  = 0;
        uint32_t query   = NOT_MEASURED;
    };

    struct KnownPanels
    {
        std::array<size_t, 8> shaders    = {};  // 0 if there are fewer
        bool                  needsSizes = false;

        bool contains(size_t shader) const { return shader && std::find(shaders.begin(), shaders.end(), shader) != shaders.end(); }
    };

    // Some menus have opaque rectangles behind their text, for example with a blurred picture of the game. They look like the
    // full-screen draw that the HUD starts after, so this asks the GPU how many pixels they cover. It only does that while
    // the frames have something that could be a panel, and the answer comes a few frames later.
    class PanelFinder
    {
    public:
        static constexpr uint32_t QUERIES_PER_RESET = 8;

        explicit PanelFinder(LogicalDevice* pLogicalDevice);
        PanelFinder(const PanelFinder&) = delete;
        ~PanelFinder();

        // Outside of a pass. Returns the first one of QUERIES_PER_RESET queries. The numbers go on after the last query of the
        // pool, so that a result that was overwritten isn't mistaken for the one of an older draw.
        uint32_t resetQueries(VkCommandBuffer commandBuffer);
        void     beginQuery(VkCommandBuffer commandBuffer, uint32_t query) const;
        void     endQuery(VkCommandBuffer commandBuffer, uint32_t query) const;

        // Not thread-safe
        void               present(std::vector<HudImageEvent> events, VkExtent2D screenExtent);
        void               forgetFrames();
        const KnownPanels& getKnownPanels() const { return known; }

    private:
        struct Frame
        {
            std::vector<HudImageEvent> events;
            uint64_t                   screenPixels;
        };

        bool wasReused(uint32_t query) const;
        bool needsSizes(const std::vector<HudImageEvent>& events) const;
        bool readSizes(Frame& frame, std::vector<uint64_t>& sizes) const;  // False if the GPU isn't done yet
        void learnFrom(const Frame& frame, const std::vector<uint64_t>& sizes);
        void add(size_t shader);
        void remove(size_t shader);

        LogicalDevice*        pLogicalDevice;
        VkQueryPool           queryPool  = VK_NULL_HANDLE;
        std::atomic<uint32_t> resetCount = 0;

        std::deque<Frame> frames;  // That the GPU can still work on
        KnownPanels       known;
        size_t            replacedShaders = 0;
    };
} // namespace vkBasalt

#endif // PANEL_FINDER_HPP_INCLUDED
