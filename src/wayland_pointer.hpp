#pragma once

#include <array>
#include <cstdint>

#include "mouse_input.hpp"

struct wl_pointer;
struct wl_pointer_listener;
struct wl_seat;
struct wl_surface;
struct zwp_relative_pointer_manager_v1;
struct zwp_relative_pointer_v1;
struct zwp_relative_pointer_v1_listener;

namespace vkBasalt
{
    class WaylandSurfaceSize;

    // Mice can send thousands of events per second, so this should only exist while the overlay is open
    class WaylandPointer
    {
    public:
        // relativeManager can be nullptr, then the mouse doesn't move while the game has locked the cursor
        WaylandPointer(wl_seat* seat, zwp_relative_pointer_manager_v1* relativeManager, WaylandSurfaceSize& surfaceSize);
        ~WaylandPointer();

        WaylandPointer(const WaylandPointer&) = delete;
        WaylandPointer& operator=(const WaylandPointer&) = delete;

        // Call before the events of a new frame are dispatched
        void beginFrame();

        // The position is in pixels of the swapchain, which has the given size
        MouseState getState(uint32_t width, uint32_t height);

        // Call every frame while the game's input is blocked. Hides the cursor of the game on the cover.
        void useCover(wl_surface* cover);

        // Whether a button was released on another surface of the game this frame.
        // The mouse can't move to the cover while a button is held.
        bool wasReleasedOutside(const wl_surface* cover) const { return releasedOn && releasedOn != cover; }

    private:
        // Events that belong together, until the compositor sends wl_pointer.frame
        struct EventGroup
        {
            bool    hasPosition = false;
            double  dx          = 0.0;
            double  dy          = 0.0;
            double  scroll      = 0.0;
            int32_t clicks      = 0;  // of the scroll wheel
        };

        static const wl_pointer_listener              listener;
        static const zwp_relative_pointer_v1_listener relativeListener;

        static void handleEnter(void* data, wl_pointer* pointer, uint32_t serial, wl_surface* surface, int32_t x, int32_t y);
        static void handleLeave(void* data, wl_pointer* pointer, uint32_t serial, wl_surface* surface);
        static void handleMotion(void* data, wl_pointer* pointer, uint32_t time, int32_t x, int32_t y);
        static void handleButton(void* data, wl_pointer* pointer, uint32_t serial, uint32_t time, uint32_t button, uint32_t state);
        static void handleAxis(void* data, wl_pointer* pointer, uint32_t time, uint32_t axis, int32_t value);
        static void handleFrame(void* data, wl_pointer* pointer);
        static void handleAxisSource(void* data, wl_pointer* pointer, uint32_t source);
        static void handleAxisStop(void* data, wl_pointer* pointer, uint32_t time, uint32_t axis);
        static void handleAxisDiscrete(void* data, wl_pointer* pointer, uint32_t axis, int32_t clicks);
        static void handleRelativeMotion(void*                    data,
                                         zwp_relative_pointer_v1* pointer,
                                         uint32_t                 timeHigh,
                                         uint32_t                 timeLow,
                                         int32_t                  dx,
                                         int32_t                  dy,
                                         int32_t                  dxUnaccelerated,
                                         int32_t                  dyUnaccelerated);

        void setPosition(int32_t x, int32_t y);

        wl_pointer*              pointer;
        zwp_relative_pointer_v1* relativePointer = nullptr;
        WaylandSurfaceSize&      surfaceSize;

        EventGroup          group;
        wl_surface*         focusedSurface = nullptr;  // only to compare, the game can have destroyed it
        wl_surface*         releasedOn     = nullptr;  // where a button was released this frame, also only to compare
        uint32_t            enterSerial    = 0;
        double              x        = 0.0;  // in surface coordinates
        double              y        = 0.0;
        std::array<bool, 3> heldButtons = {};
        std::array<bool, 3> clicked     = {};  // pressed this frame, maybe already released
        float               scroll      = 0.0f;
    };
} // namespace vkBasalt
