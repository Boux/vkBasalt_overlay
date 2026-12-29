#pragma once

struct wl_display;

namespace vkBasalt
{
    // Our own connection to the compositor, for everything that doesn't need the game's.
    // The game can't notice it, and an error on it doesn't close the game.
    class WaylandOwnDisplay
    {
    public:
        WaylandOwnDisplay();
        ~WaylandOwnDisplay();

        WaylandOwnDisplay(const WaylandOwnDisplay&) = delete;
        WaylandOwnDisplay& operator=(const WaylandOwnDisplay&) = delete;

        // nullptr if the connection failed
        wl_display* get() const { return display; }

        // Handles the events that have arrived and sends our requests, never waits for the compositor
        void update();

    private:
        wl_display* display;
    };
} // namespace vkBasalt
