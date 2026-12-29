#pragma once

#include <cstdint>
#include <memory>

#include "keyboard_input.hpp"
#include "mouse_input.hpp"
#include "wayland_invisible_surface.hpp"

struct wl_callback;
struct wl_callback_listener;
struct wl_display;
struct wl_event_queue;
struct wl_registry;
struct wl_registry_listener;
struct wl_seat;
struct wl_seat_listener;
struct wl_subcompositor;
struct wl_surface;
struct zwp_relative_pointer_manager_v1;

namespace vkBasalt
{
    class WaylandInputCover;
    class WaylandKeyboard;
    class WaylandOwnDisplay;
    class WaylandPointer;
    class WaylandRefocus;
    class WaylandSurfaceSize;

    // Wayland only sends input to the connection that the focused surface belongs to, so we have to use the game's.
    // A protocol error closes the connection, and that closes the game.
    // Only use this during calls where the game has to keep the connection open, like presenting to its surface.
    class WaylandConnection
    {
    public:
        // Doesn't use the connection before the first update
        WaylandConnection(wl_display* display, wl_surface* gameSurface);
        ~WaylandConnection();

        WaylandConnection(const WaylandConnection&) = delete;
        WaylandConnection& operator=(const WaylandConnection&) = delete;

        // Call every frame. Handles the events that the game or the driver has read, and never waits for new ones.
        // The mouse state is only available after an update with needsMouse.
        // blockMouse keeps clicks and scrolling away from the game, and needs needsMouse.
        void update(const Size& swapchainSize, bool needsMouse, bool blockMouse);

        bool isGamescope() const { return gamescope; }

        bool          isFocused() const;
        bool          isKeyPressed(uint32_t keySym) const;
        KeyboardState getKeyboardState() const;

        // The position is in pixels of the swapchain, which has the given size
        MouseState getMouseState(uint32_t width, uint32_t height);

    private:
        static const wl_registry_listener registryListener;
        static const wl_seat_listener     seatListener;
        static const wl_callback_listener coverRemovedListener;

        static void handleGlobal(void* data, wl_registry* registry, uint32_t name, const char* interface, uint32_t version);
        static void handleGlobalRemove(void* data, wl_registry* registry, uint32_t name);
        static void handleSeatCapabilities(void* data, wl_seat* seat, uint32_t capabilities);
        static void handleSeatName(void* data, wl_seat* seat, const char* name);
        static void handleCoverRemoved(void* data, wl_callback* callback, uint32_t);

        void connect();
        void updateOwnDisplay(bool needsMouse);
        void updatePointer(bool needsMouse);
        void updateCover(const Size& swapchainSize, bool needsCover);
        void removeCover();

        wl_display*                         display;
        wl_surface*                         gameSurface;
        wl_event_queue*                     queue           = nullptr;
        wl_display*                         queueDisplay    = nullptr;  // display, but new objects use our queue
        wl_registry*                        registry        = nullptr;
        wl_seat*                            seat            = nullptr;
        zwp_relative_pointer_manager_v1*    relativeManager = nullptr;
        wl_subcompositor*                   subcompositor   = nullptr;
        InvisibleSurfaceGlobals             coverGlobals;
        wl_callback*                        coverRemovedCallback = nullptr;
        bool                                gamescope       = false;
        bool                                hasPointer      = false;
        std::unique_ptr<WaylandKeyboard>    keyboard;
        std::unique_ptr<WaylandOwnDisplay>  ownDisplay;   // exists since the overlay was first opened
        std::unique_ptr<WaylandSurfaceSize> surfaceSize;  // uses ownDisplay
        std::unique_ptr<WaylandRefocus>     refocus;      // uses ownDisplay
        std::unique_ptr<WaylandPointer>     pointer;      // uses surfaceSize
        std::unique_ptr<WaylandInputCover>  cover;
    };
} // namespace vkBasalt
