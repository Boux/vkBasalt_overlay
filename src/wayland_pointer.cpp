#include "wayland_pointer.hpp"

#include "wayland_surface_size.hpp"

#include <algorithm>

#include <linux/input-event-codes.h>

#include <wayland-client.h>

#include "relative-pointer-unstable-v1-client-protocol.h"

namespace vkBasalt
{
    // For touchpads. SDL and GLFW use the same value.
    constexpr double SCROLL_PER_WHEEL_CLICK = 10.0;

    constexpr std::array<uint32_t, 3> BUTTONS = {BTN_LEFT, BTN_RIGHT, BTN_MIDDLE};

    const wl_pointer_listener WaylandPointer::listener = {
        .enter         = handleEnter,
        .leave         = handleLeave,
        .motion        = handleMotion,
        .button        = handleButton,
        .axis          = handleAxis,
        .frame         = handleFrame,
        .axis_source   = handleAxisSource,
        .axis_stop     = handleAxisStop,
        .axis_discrete = handleAxisDiscrete,
    };

    const zwp_relative_pointer_v1_listener WaylandPointer::relativeListener = {handleRelativeMotion};

    WaylandPointer::WaylandPointer(wl_seat* seat, zwp_relative_pointer_manager_v1* relativeManager, WaylandSurfaceSize& surfaceSize)
        : pointer(wl_seat_get_pointer(seat)), surfaceSize(surfaceSize)
    {
        wl_pointer_add_listener(pointer, &listener, this);
        if (!relativeManager)
            return;

        relativePointer = zwp_relative_pointer_manager_v1_get_relative_pointer(relativeManager, pointer);
        zwp_relative_pointer_v1_add_listener(relativePointer, &relativeListener, this);
    }

    WaylandPointer::~WaylandPointer()
    {
        if (relativePointer)
            zwp_relative_pointer_v1_destroy(relativePointer);
        if (wl_pointer_get_version(pointer) >= WL_POINTER_RELEASE_SINCE_VERSION)
            wl_pointer_release(pointer);
        else
            wl_pointer_destroy(pointer);
    }

    void WaylandPointer::beginFrame()
    {
        clicked    = {};
        scroll     = 0.0f;
        releasedOn = nullptr;
    }

    void WaylandPointer::useCover(wl_surface* cover)
    {
        // Every frame, because Wine shows its cursor again after the mouse has entered the cover
        if (focusedSurface == cover)
            wl_pointer_set_cursor(pointer, enterSerial, nullptr, 0, 0);
    }

    MouseState WaylandPointer::getState(uint32_t width, uint32_t height)
    {
        const Size size = surfaceSize.estimate({(double) width, (double) height});
        x               = std::clamp(x, 0.0, size.width);
        y               = std::clamp(y, 0.0, size.height);

        MouseState state;
        state.hasPosition  = focusedSurface != nullptr;
        state.x            = x * width / size.width;
        state.y            = y * height / size.height;
        state.leftButton   = heldButtons[0] || clicked[0];
        state.rightButton  = heldButtons[1] || clicked[1];
        state.middleButton = heldButtons[2] || clicked[2];
        state.scrollDelta  = scroll;
        return state;
    }

    void WaylandPointer::setPosition(int32_t newX, int32_t newY)
    {
        x                 = wl_fixed_to_double(newX);
        y                 = wl_fixed_to_double(newY);
        group.hasPosition = true;
        surfaceSize.addMousePosition(x, y);
    }

    void WaylandPointer::handleEnter(void* data, wl_pointer*, uint32_t serial, wl_surface* surface, int32_t x, int32_t y)
    {
        auto* self           = (WaylandPointer*) data;
        self->focusedSurface = surface;
        self->enterSerial    = serial;
        self->setPosition(x, y);
    }

    void WaylandPointer::handleLeave(void* data, wl_pointer*, uint32_t, wl_surface*)
    {
        auto* self           = (WaylandPointer*) data;
        self->focusedSurface = nullptr;
        self->heldButtons    = {};
    }

    void WaylandPointer::handleMotion(void* data, wl_pointer*, uint32_t, int32_t x, int32_t y)
    {
        ((WaylandPointer*) data)->setPosition(x, y);
    }

    void WaylandPointer::handleButton(void* data, wl_pointer*, uint32_t, uint32_t, uint32_t button, uint32_t state)
    {
        auto*      self      = (WaylandPointer*) data;
        const bool isPressed = state == WL_POINTER_BUTTON_STATE_PRESSED;
        if (!isPressed)
            self->releasedOn = self->focusedSurface;

        const auto known = std::find(BUTTONS.begin(), BUTTONS.end(), button);
        if (known == BUTTONS.end())
            return;

        const auto index         = known - BUTTONS.begin();
        self->heldButtons[index] = isPressed;
        self->clicked[index] |= isPressed;
    }

    void WaylandPointer::handleAxis(void* data, wl_pointer*, uint32_t, uint32_t axis, int32_t value)
    {
        if (axis == WL_POINTER_AXIS_VERTICAL_SCROLL)
            ((WaylandPointer*) data)->group.scroll += wl_fixed_to_double(value);
    }

    void WaylandPointer::handleAxisDiscrete(void* data, wl_pointer*, uint32_t axis, int32_t clicks)
    {
        if (axis == WL_POINTER_AXIS_VERTICAL_SCROLL)
            ((WaylandPointer*) data)->group.clicks += clicks;
    }

    void WaylandPointer::handleRelativeMotion(
        void* data, zwp_relative_pointer_v1*, uint32_t, uint32_t, int32_t dx, int32_t dy, int32_t, int32_t)
    {
        EventGroup& group = ((WaylandPointer*) data)->group;
        group.dx += wl_fixed_to_double(dx);
        group.dy += wl_fixed_to_double(dy);
    }

    void WaylandPointer::handleFrame(void* data, wl_pointer*)
    {
        auto*             self  = (WaylandPointer*) data;
        const EventGroup& group = self->group;

        // While the game has locked the cursor, the mouse only sends relative motion
        if (!group.hasPosition)
        {
            self->x += group.dx;
            self->y += group.dy;
        }

        // Wayland scrolls down with positive values
        self->scroll -= group.clicks ? group.clicks : group.scroll / SCROLL_PER_WHEEL_CLICK;
        self->group = EventGroup();
    }

    void WaylandPointer::handleAxisSource(void*, wl_pointer*, uint32_t) {}
    void WaylandPointer::handleAxisStop(void*, wl_pointer*, uint32_t, uint32_t) {}
} // namespace vkBasalt
