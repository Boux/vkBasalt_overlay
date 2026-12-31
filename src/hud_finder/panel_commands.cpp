#include "hud_finder/panel_commands.hpp"

#include "thread_exit.hpp"

namespace vkBasalt
{
    using Kind = HudImageEvent::Kind;

    void PanelCommands::begin(VkCommandBuffer newCommandBuffer, PanelFinder& finder, const KnownPanels& newKnown)
    {
        commandBuffer = newCommandBuffer;
        pFinder       = &finder;
        known         = newKnown;
    }

    void PanelCommands::beginPass(const RecordedImage& image, bool keepsImage)
    {
        if (!pFinder)
            return;

        isInPass = true;
        imageId  = image.id;
        last     = Kind::Cover;  // Everything else is new then
        if (!keepsImage)
            addEvent(Kind::Start);
    }

    void PanelCommands::prepareQueries()
    {
        if (!isInPass || !known.needsSizes || remainingQueries * 2 >= PanelFinder::QUERIES_PER_RESET)
            return;

        nextQuery        = pFinder->resetQueries(commandBuffer);
        remainingQueries = PanelFinder::QUERIES_PER_RESET;
    }

    void PanelCommands::add(const RecordedImage& image, Kind kind)
    {
        if (pFinder)
            events.push_back({kind, image.id});
    }

    void PanelCommands::add(const PanelCommands& later)
    {
        events.insert(events.end(), later.events.begin(), later.events.end());
    }

    void PanelCommands::addCover(size_t shader, bool canMeasure)
    {
        if (!isInPass)
            return;

        // Several draws can come with one call, those are measured together
        const bool isMeasured = canMeasure && remainingQueries && openQuery == HudImageEvent::NOT_MEASURED;
        if (isMeasured)
        {
            openQuery = nextQuery++;
            remainingQueries--;
        }
        addEvent(Kind::Cover, shader, isMeasured ? openQuery : HudImageEvent::NOT_MEASURED);
    }

    void PanelCommands::addEvent(Kind kind, size_t shader, uint32_t query)
    {
        constexpr auto add = +[](PanelCommands* pCommands, const HudImageEvent* pEvent) { pCommands->events.push_back(*pEvent); };

        last = kind;
        const HudImageEvent event = {kind, imageId, shader, query};
        callBeforeThreadExit<add, void, PanelCommands*, const HudImageEvent*>(this, &event);
    }
} // namespace vkBasalt
