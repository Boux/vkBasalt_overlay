#pragma once

#include <cstdint>
#include <memory>

#include "keyboard_input.hpp"

struct wl_display;
struct wl_event_queue;
struct wl_registry;
struct wl_registry_listener;
struct wl_seat;
struct wl_seat_listener;

namespace vkBasalt
{
    class WaylandKeyboard;

    // Wayland only sends input to the connection that the focused surface belongs to, so we have to use the game's.
    // A protocol error closes the connection, and that closes the game.
    // Only use this during calls where the game has to keep the connection open, like presenting to its surface.
    class WaylandConnection
    {
    public:
        // Doesn't use the connection before the first update
        explicit WaylandConnection(wl_display* display);
        ~WaylandConnection();

        WaylandConnection(const WaylandConnection&) = delete;
        WaylandConnection& operator=(const WaylandConnection&) = delete;

        // Call every frame. Handles the events that the game or the driver has read, and never waits for new ones.
        void update();

        bool isGamescope() const { return gamescope; }

        bool          isFocused() const;
        bool          isKeyPressed(uint32_t keySym) const;
        KeyboardState getKeyboardState() const;

    private:
        static const wl_registry_listener registryListener;
        static const wl_seat_listener     seatListener;

        static void handleGlobal(void* data, wl_registry* registry, uint32_t name, const char* interface, uint32_t version);
        static void handleGlobalRemove(void* data, wl_registry* registry, uint32_t name);
        static void handleSeatCapabilities(void* data, wl_seat* seat, uint32_t capabilities);
        static void handleSeatName(void* data, wl_seat* seat, const char* name);

        void connect();

        wl_display*                      display;
        wl_event_queue*                  queue     = nullptr;
        wl_registry*                     registry  = nullptr;
        wl_seat*                         seat      = nullptr;
        bool                             gamescope = false;
        std::unique_ptr<WaylandKeyboard> keyboard;
    };
} // namespace vkBasalt
