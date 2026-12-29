#pragma once

#include <cstdint>

#include "wayland_invisible_surface.hpp"

struct wl_callback;
struct wl_callback_listener;
struct wl_subcompositor;
struct wl_subsurface;

namespace vkBasalt
{
    // An invisible surface on top of the game's surface. The mouse is then on a surface that the game doesn't know, so
    // the game ignores its clicks. It's part of the game's window and can't block anything outside of it.
    class WaylandInputCover
    {
    public:
        WaylandInputCover(const InvisibleSurfaceGlobals& globals, wl_subcompositor* subcompositor, wl_surface* gameSurface);
        ~WaylandInputCover();

        WaylandInputCover(const WaylandInputCover&) = delete;
        WaylandInputCover& operator=(const WaylandInputCover&) = delete;

        wl_surface* getSurface() const { return surface.get(); }
        void        setSize(const Size& size) { surface.setSize(size); }

        // Returns true once, when the compositor has shown the cover
        bool takeShown();

    private:
        static const wl_callback_listener frameListener;

        static void handleFrame(void* data, wl_callback* callback, uint32_t time);

        WaylandInvisibleSurface surface;
        wl_subsurface*          subsurface;
        wl_callback*            frameCallback;
        bool                    wasShown = false;
    };
} // namespace vkBasalt
