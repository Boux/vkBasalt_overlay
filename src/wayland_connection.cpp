#include "wayland_connection.hpp"

#include "logger.hpp"
#include "wayland_input_cover.hpp"
#include "wayland_keyboard.hpp"
#include "wayland_own_display.hpp"
#include "wayland_pointer.hpp"
#include "wayland_refocus.hpp"
#include "wayland_surface_size.hpp"

#include <algorithm>
#include <string_view>

#include <wayland-client.h>

#include "relative-pointer-unstable-v1-client-protocol.h"

namespace vkBasalt
{
    constexpr uint32_t MAX_SEAT_VERSION         = 5;
    constexpr uint32_t RELATIVE_MANAGER_VERSION = 1;
    constexpr uint32_t SUBCOMPOSITOR_VERSION    = 1;

    const wl_registry_listener WaylandConnection::registryListener     = {handleGlobal, handleGlobalRemove};
    const wl_seat_listener     WaylandConnection::seatListener         = {handleSeatCapabilities, handleSeatName};
    const wl_callback_listener WaylandConnection::coverRemovedListener = {handleCoverRemoved};

    WaylandConnection::WaylandConnection(wl_display* display, wl_surface* gameSurface) : display(display), gameSurface(gameSurface) {}

    WaylandConnection::~WaylandConnection()
    {
        if (!queue)
            return;

        keyboard.reset();
        pointer.reset();
        cover.reset();
        coverGlobals.destroy();
        if (coverRemovedCallback)
            wl_callback_destroy(coverRemovedCallback);
        if (subcompositor)
            wl_subcompositor_destroy(subcompositor);
        if (relativeManager)
            zwp_relative_pointer_manager_v1_destroy(relativeManager);
        if (seat && wl_seat_get_version(seat) >= WL_SEAT_RELEASE_SINCE_VERSION)
            wl_seat_release(seat);
        else if (seat)
            wl_seat_destroy(seat);
        wl_registry_destroy(registry);
        wl_proxy_wrapper_destroy(queueDisplay);
        wl_event_queue_destroy(queue);
    }

    void WaylandConnection::connect()
    {
        // The game must not receive our events, so everything we create has to inherit our own queue
        queue        = wl_display_create_queue(display);
        queueDisplay = (wl_display*) wl_proxy_create_wrapper(display);
        wl_proxy_set_queue((wl_proxy*) queueDisplay, queue);

        registry = wl_display_get_registry(queueDisplay);
        wl_registry_add_listener(registry, &registryListener, this);
        Logger::debug("using the Wayland connection of the game for input");
    }

    void WaylandConnection::update(const Size& swapchainSize, bool needsMouse, bool blockMouse)
    {
        if (!queue)
            connect();
        if (keyboard)
            keyboard->beginFrame();
        if (pointer)
            pointer->beginFrame();

        wl_display_dispatch_queue_pending(display, queue);
        updateOwnDisplay(needsMouse);
        updatePointer(needsMouse);
        updateCover(swapchainSize, needsMouse && blockMouse);
        wl_display_flush(display);
    }

    void WaylandConnection::updateOwnDisplay(bool needsMouse)
    {
        if (needsMouse && !ownDisplay)
        {
            ownDisplay  = std::make_unique<WaylandOwnDisplay>();
            surfaceSize = std::make_unique<WaylandSurfaceSize>(ownDisplay->get());
            refocus     = std::make_unique<WaylandRefocus>(ownDisplay->get());
        }

        const bool isRefocusing = refocus && refocus->isPending();
        if (!needsMouse && !isRefocusing)
            return;

        refocus->update();
        ownDisplay->update();
    }

    void WaylandConnection::updatePointer(bool needsMouse)
    {
        if (!needsMouse || !hasPointer)
        {
            pointer.reset();
            return;
        }

        if (!pointer)
            pointer = std::make_unique<WaylandPointer>(seat, relativeManager, *surfaceSize);
    }

    void WaylandConnection::updateCover(const Size& swapchainSize, bool needsCover)
    {
        if (!needsCover || !pointer || !subcompositor || !coverGlobals.isComplete())
        {
            removeCover();
            return;
        }

        if (!cover)
            cover = std::make_unique<WaylandInputCover>(coverGlobals, subcompositor, gameSurface);
        cover->setSize(surfaceSize->estimate(swapchainSize));
        pointer->useCover(cover->getSurface());

        if (cover->takeShown() || pointer->wasReleasedOutside(cover->getSurface()))
            refocus->start();
    }

    void WaylandConnection::removeCover()
    {
        if (!cover)
            return;

        cover.reset();

        // The refocus uses another connection, so it has to wait until the compositor has removed the cover
        if (coverRemovedCallback)
            wl_callback_destroy(coverRemovedCallback);
        coverRemovedCallback = wl_display_sync(queueDisplay);
        wl_callback_add_listener(coverRemovedCallback, &coverRemovedListener, this);
    }

    void WaylandConnection::handleCoverRemoved(void* data, wl_callback* callback, uint32_t)
    {
        auto* self                 = (WaylandConnection*) data;
        self->coverRemovedCallback = nullptr;
        wl_callback_destroy(callback);
        self->refocus->start();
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
        self->coverGlobals.bind(registry, name, interfaceName);
        if (interfaceName == wl_subcompositor_interface.name)
            self->subcompositor = (wl_subcompositor*) wl_registry_bind(registry, name, &wl_subcompositor_interface, SUBCOMPOSITOR_VERSION);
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
