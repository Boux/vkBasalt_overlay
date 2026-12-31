#ifndef PANEL_COMMANDS_HPP_INCLUDED
#define PANEL_COMMANDS_HPP_INCLUDED

#include <cstdint>
#include <vector>

#include "frame_recorder/frame_list.hpp"
#include "hud_finder/panel_finder.hpp"
#include "vulkan_include.hpp"

namespace vkBasalt
{
    // Tells PanelFinder what one command buffer draws to the screen-sized images
    class PanelCommands
    {
    public:
        // Without this, nothing is a panel
        void begin(VkCommandBuffer newCommandBuffer, PanelFinder& finder, const KnownPanels& newKnown);

        void beginPass(const RecordedImage& image, bool keepsImage);
        void prepareQueries();  // Right before the pass begins, because it isn't possible later
        void endPass() { isInPass = false; }
        void add(const RecordedImage& image, HudImageEvent::Kind kind);  // Outside of a pass
        void add(const PanelCommands& later);

        // The game calls these for every draw. They can't have anything with a destructor in them, see callBeforeThreadExit
        void addCover(size_t shader, bool canMeasure);
        void addOther(HudImageEvent::Kind kind)
        {
            // Only a cover can change something after a start
            if (isInPass && kind != last && last != HudImageEvent::Kind::Start)
                addEvent(kind);
        }
        bool isPanel(size_t shader) const { return isInPass && known.contains(shader); }

        // Right before and after the draw that was added last
        void beginDraw()
        {
            if (openQuery != HudImageEvent::NOT_MEASURED)
                pFinder->beginQuery(commandBuffer, openQuery);
        }
        void endDraw()
        {
            if (openQuery == HudImageEvent::NOT_MEASURED)
                return;
            pFinder->endQuery(commandBuffer, openQuery);
            openQuery = HudImageEvent::NOT_MEASURED;
        }

        const std::vector<HudImageEvent>& getEvents() const { return events; }

    private:
        void addEvent(HudImageEvent::Kind kind, size_t shader = 0, uint32_t query = HudImageEvent::NOT_MEASURED);

        VkCommandBuffer            commandBuffer = VK_NULL_HANDLE;
        PanelFinder*               pFinder       = nullptr;
        KnownPanels                known;
        std::vector<HudImageEvent> events;

        bool                isInPass         = false;
        uint32_t            imageId          = 0;
        HudImageEvent::Kind last             = HudImageEvent::Kind::Start;
        uint32_t            nextQuery        = 0;
        uint32_t            remainingQueries = 0;
        uint32_t            openQuery        = HudImageEvent::NOT_MEASURED;
    };
} // namespace vkBasalt

#endif // PANEL_COMMANDS_HPP_INCLUDED
