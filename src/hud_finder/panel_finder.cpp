#include "hud_finder/panel_finder.hpp"

#include <set>
#include <sstream>
#include <unordered_map>
#include <utility>

#include "logger.hpp"

namespace vkBasalt
{
    namespace
    {
        using Kind = HudImageEvent::Kind;

        constexpr uint32_t QUERY_COUNT = 2048;

        // A query keeps its old result until the GPU resets it, so it can't be read right away
        constexpr size_t FRAMES_BEFORE_READING = 4;
        constexpr size_t MAX_FRAMES            = 16;

        // What the frame has drawn to one image so far
        struct Progress
        {
            bool hasPicture = false;
            bool hasHud     = false;

            void add(Kind kind)
            {
                hasHud     = kind == Kind::Blended && hasPicture;
                hasPicture = kind != Kind::Start && (hasPicture || kind == Kind::Cover);
            }
        };

        bool isSmall(uint64_t size, uint64_t largestSize)
        {
            return size * 10 < largestSize * 9;
        }
    } // namespace

    PanelFinder::PanelFinder(LogicalDevice* pLogicalDevice) : pLogicalDevice(pLogicalDevice)
    {
        if (!pLogicalDevice->supportsPreciseQueries)
            return;

        VkQueryPoolCreateInfo createInfo = {};
        createInfo.sType                 = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO;
        createInfo.queryType             = VK_QUERY_TYPE_OCCLUSION;
        createInfo.queryCount            = QUERY_COUNT;
        if (pLogicalDevice->vkd.CreateQueryPool(pLogicalDevice->device, &createInfo, nullptr, &queryPool) != VK_SUCCESS)
            queryPool = VK_NULL_HANDLE;
    }

    PanelFinder::~PanelFinder()
    {
        pLogicalDevice->vkd.DestroyQueryPool(pLogicalDevice->device, queryPool, nullptr);
    }

    uint32_t PanelFinder::resetQueries(VkCommandBuffer commandBuffer)
    {
        const uint32_t firstQuery = resetCount++ * QUERIES_PER_RESET;
        pLogicalDevice->vkd.CmdResetQueryPool(commandBuffer, queryPool, firstQuery % QUERY_COUNT, QUERIES_PER_RESET);
        return firstQuery;
    }

    void PanelFinder::beginQuery(VkCommandBuffer commandBuffer, uint32_t query) const
    {
        pLogicalDevice->vkd.CmdBeginQuery(commandBuffer, queryPool, query % QUERY_COUNT, VK_QUERY_CONTROL_PRECISE_BIT);
    }

    void PanelFinder::endQuery(VkCommandBuffer commandBuffer, uint32_t query) const
    {
        pLogicalDevice->vkd.CmdEndQuery(commandBuffer, queryPool, query % QUERY_COUNT);
    }

    bool PanelFinder::wasReused(uint32_t query) const
    {
        return resetCount * QUERIES_PER_RESET - query > QUERY_COUNT;
    }

    void PanelFinder::present(std::vector<HudImageEvent> events, VkExtent2D screenExtent)
    {
        known.needsSizes = queryPool && needsSizes(events);
        frames.push_back({std::move(events), uint64_t(screenExtent.width) * screenExtent.height});
        if (frames.size() <= FRAMES_BEFORE_READING)
            return;

        std::vector<uint64_t> sizes;
        const bool            isDone = readSizes(frames.front(), sizes);
        if (isDone)
            learnFrom(frames.front(), sizes);
        if (isDone || frames.size() > MAX_FRAMES)
            frames.pop_front();
    }

    // A known shader is always measured, because the game can also use it for the whole screen
    bool PanelFinder::needsSizes(const std::vector<HudImageEvent>& events) const
    {
        std::unordered_map<uint32_t, Progress> images;
        return std::any_of(events.begin(), events.end(), [&](const HudImageEvent& event) {
            Progress&  image  = images[event.imageId];
            const bool hasHud = image.hasHud;
            image.add(event.kind);
            return event.kind == Kind::Cover && (hasHud || known.contains(event.shader));
        });
    }

    void PanelFinder::forgetFrames()
    {
        frames.clear();
        known.needsSizes = false;
    }

    bool PanelFinder::readSizes(Frame& frame, std::vector<uint64_t>& sizes) const
    {
        return std::all_of(frame.events.begin(), frame.events.end(), [&](HudImageEvent& event) {
            uint64_t& size = sizes.emplace_back(frame.screenPixels);
            if (event.isMeasured() && wasReused(event.query))
                event.query = HudImageEvent::NOT_MEASURED;
            if (!event.isMeasured())
                return true;

            const uint32_t query = event.query % QUERY_COUNT;
            return pLogicalDevice->vkd.GetQueryPoolResults(
                       pLogicalDevice->device, queryPool, query, 1, sizeof(size), &size, sizeof(size), VK_QUERY_RESULT_64_BIT)
                   == VK_SUCCESS;
        });
    }

    void PanelFinder::learnFrom(const Frame& frame, const std::vector<uint64_t>& sizes)
    {
        uint64_t largestSize = 0;
        for (size_t i = 0; i < sizes.size(); i++)
            largestSize = frame.events[i].kind == Kind::Cover ? std::max(largestSize, sizes[i]) : largestSize;

        std::unordered_map<uint32_t, Progress> images;
        std::set<size_t>                       panels;
        std::set<size_t>                       fullScreen;
        std::set<size_t>                       unknown;
        for (size_t i = 0; i < sizes.size(); i++)
        {
            const HudImageEvent& event  = frame.events[i];
            Progress&            image  = images[event.imageId];
            const bool           hasHud = image.hasHud;

            const bool isPanel = event.kind == Kind::Cover && event.isMeasured() && isSmall(sizes[i], largestSize);
            if (isPanel && hasHud)
            {
                panels.insert(event.shader);
                continue;
            }

            image.add(event.kind);
            if (event.kind == Kind::Cover && event.isMeasured() && !isPanel)
                fullScreen.insert(event.shader);
            if (event.kind == Kind::Cover && !event.isMeasured() && !hasHud)
                unknown.insert(event.shader);
        }

        // Starting the HUD at a full-screen draw is the safe choice for a shader that does both
        std::for_each(fullScreen.begin(), fullScreen.end(), [&](size_t shader) { remove(shader); });
        for (size_t shader : panels)
        {
            if (!fullScreen.contains(shader) && !unknown.contains(shader))
                add(shader);
        }
    }

    void PanelFinder::add(size_t shader)
    {
        if (!shader || known.contains(shader))
            return;

        std::stringstream text;
        text << "found HUD panels, drawn with shader " << std::hex << shader;
        Logger::info(text.str());

        const auto free = std::find(known.shaders.begin(), known.shaders.end(), size_t(0));
        size_t&    slot = free != known.shaders.end() ? *free : known.shaders[replacedShaders++ % known.shaders.size()];
        slot            = shader;
    }

    void PanelFinder::remove(size_t shader)
    {
        if (!known.contains(shader))
            return;

        std::stringstream text;
        text << "shader " << std::hex << shader << " also draws the whole screen, so it isn't used to find HUD panels";
        Logger::info(text.str());
        std::replace(known.shaders.begin(), known.shaders.end(), shader, size_t(0));
    }
} // namespace vkBasalt
