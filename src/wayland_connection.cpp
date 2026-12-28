#include "wayland_connection.hpp"

#include "logger.hpp"
#include "wayland_keyboard.hpp"
#include "wayland_pointer.hpp"
#include "wayland_surface_size.hpp"

#include <algorithm>
#include <string_view>

#include <wayland-client.h>

#include "relative-pointer-unstable-v1-client-protocol.h"

namespace vkBasalt
{
    constexpr uint32_t MAX_SEAT_VERSION         = 5;
    constexpr uint32_t RELATIVE_MANAGER_VERSION = 1;

    const wl_registry_listener WaylandConnection::registryListener = {handleGlobal, handleGlobalRemove};
    const wl_seat_listener     WaylandConnection::seatListener     = {handleSeatCapabilities, handleSeatName};

    WaylandConnection::WaylandConnection(wl_display* display) : display(display) {}

    WaylandConnection::~WaylandConnection()
    {
        if (!queue)
            return;

        keyboard.reset();
        pointer.reset();
        if (relativeManager)
            zwp_relative_pointer_manager_v1_destroy(relativeManager);
        if (seat && wl_seat_get_version(seat) >= WL_SEAT_RELEASE_SINCE_VERSION)
            wl_seat_release(seat);
        else if (seat)
            wl_seat_destroy(seat);
        wl_registry_destroy(registry);
        wl_event_queue_destroy(queue);
    }

    void WaylandConnection::connect()
    {
        // The game must not receive our events, so everything we create has to inherit our own queue
        queue         = wl_display_create_queue(display);
        auto* wrapper = (wl_display*) wl_proxy_create_wrapper(display);
        wl_proxy_set_queue((wl_proxy*) wrapper, queue);
        registry = wl_display_get_registry(wrapper);
        wl_proxy_wrapper_destroy(wrapper);

        wl_registry_add_listener(registry, &registryListener, this);
        Logger::debug("using the Wayland connection of the game for input");
    }

    void WaylandConnection::update(bool needsMouse)
    {
        if (!queue)
            connect();
        if (keyboard)
            keyboard->beginFrame();
        if (pointer)
            pointer->beginFrame();

        wl_display_dispatch_queue_pending(display, queue);
        updatePointer(needsMouse);
        wl_display_flush(display);
    }

    void WaylandConnection::updatePointer(bool needsMouse)
    {
        if (!needsMouse || !hasPointer)
        {
            pointer.reset();
            return;
        }

        if (!surfaceSize)
            surfaceSize = std::make_unique<WaylandSurfaceSize>();
        surfaceSize->update();

        if (!pointer)
            pointer = std::make_unique<WaylandPointer>(seat, relativeManager, *surfaceSize);
    }

    bool WaylandConnection::isFocused() const
    {
        return keyboard && keyboard->isFocused();
    }

    bool WaylandConnection::isKeyPressed(uint32_t keySym) const
    {
        return keyboard && keyboard->isKeyPressed(keySym);
    }

    KeyboardState WaylandConnection::getKeyboardState() const
    {
        return keyboard ? keyboard->getState() : KeyboardState();
    }

    MouseState WaylandConnection::getMouseState(uint32_t width, uint32_t height)
    {
        return pointer ? pointer->getState(width, height) : MouseState();
    }

    void WaylandConnection::handleGlobal(void* data, wl_registry* registry, uint32_t name, const char* interface, uint32_t version)
    {
        auto*                  self = (WaylandConnection*) data;
        const std::string_view interfaceName(interface);
        if (interfaceName.starts_with("gamescope_swapchain_factory"))
            self->gamescope = true;
        if (interfaceName == zwp_relative_pointer_manager_v1_interface.name)
            self->relativeManager = (zwp_relative_pointer_manager_v1*) wl_registry_bind(
                registry, name, &zwp_relative_pointer_manager_v1_interface, RELATIVE_MANAGER_VERSION);

        if (interfaceName != wl_seat_interface.name || self->seat)
            return;

        self->seat = (wl_seat*) wl_registry_bind(registry, name, &wl_seat_interface, std::min(version, MAX_SEAT_VERSION));
        wl_seat_add_listener(self->seat, &seatListener, self);
    }

    void WaylandConnection::handleGlobalRemove(void*, wl_registry*, uint32_t) {}

    void WaylandConnection::handleSeatCapabilities(void* data, wl_seat* seat, uint32_t capabilities)
    {
        auto*      self        = (WaylandConnection*) data;
        const bool hasKeyboard = capabilities & WL_SEAT_CAPABILITY_KEYBOARD;
        self->hasPointer       = capabilities & WL_SEAT_CAPABILITY_POINTER;
        if (!self->hasPointer)
            self->pointer.reset();
        if (hasKeyboard == (self->keyboard != nullptr))
            return;

        Logger::debug(std::string("Wayland keyboard ") + (hasKeyboard ? "added" : "removed"));
        self->keyboard = hasKeyboard ? std::make_unique<WaylandKeyboard>(seat) : nullptr;
    }

    void WaylandConnection::handleSeatName(void*, wl_seat*, const char*) {}
} // namespace vkBasalt
