#include "wayland_own_display.hpp"

#include <poll.h>

#include <wayland-client.h>

namespace vkBasalt
{
    WaylandOwnDisplay::WaylandOwnDisplay() : display(wl_display_connect(nullptr)) {}

    WaylandOwnDisplay::~WaylandOwnDisplay()
    {
        if (display)
            wl_display_disconnect(display);
    }

    void WaylandOwnDisplay::update()
    {
        if (!display)
            return;

        wl_display_dispatch_pending(display);
        wl_display_flush(display);
        if (wl_display_prepare_read(display) != 0)
            return;

        pollfd connection = {wl_display_get_fd(display), POLLIN, 0};
        if (poll(&connection, 1, 0) > 0)
            wl_display_read_events(display);
        else
            wl_display_cancel_read(display);
        wl_display_dispatch_pending(display);
        wl_display_flush(display);
    }
} // namespace vkBasalt
