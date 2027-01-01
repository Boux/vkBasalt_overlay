#include "wayland_clipboard_offer.hpp"

#include <string_view>

#include <fcntl.h>
#include <poll.h>
#include <unistd.h>

#include <wayland-client.h>

#include "ext-data-control-v1-client-protocol.h"

namespace vkBasalt
{
    constexpr const char* TEXT_TYPES[] = {"text/plain;charset=utf-8", "text/plain", "UTF8_STRING", "STRING", "TEXT"};

    // For a program that wants the text but doesn't read it
    constexpr int MAX_WAIT_MS = 1000;

    const ext_data_control_device_v1_listener WaylandClipboardOffer::deviceListener = {
        .data_offer        = [](void*, ext_data_control_device_v1*, ext_data_control_offer_v1* offer) { ext_data_control_offer_v1_destroy(offer); },
        .selection         = [](void*, ext_data_control_device_v1*, ext_data_control_offer_v1*) {},
        .finished          = [](void* data, ext_data_control_device_v1*) { ((WaylandClipboardOffer*) data)->isActive = false; },
        .primary_selection = [](void*, ext_data_control_device_v1*, ext_data_control_offer_v1*) {},
    };
    const ext_data_control_source_v1_listener WaylandClipboardOffer::sourceListener = {handleSend, handleCancelled};

    WaylandClipboardOffer::WaylandClipboardOffer(const std::string& text) : text(text)
    {
        wl_display* display = control.ownDisplay.get();
        if (!display)
            return;

        wl_display_roundtrip(display);
        if (!control.manager || !control.seat)
            return;

        device = ext_data_control_manager_v1_get_data_device(control.manager, control.seat);
        source = ext_data_control_manager_v1_create_data_source(control.manager);
        ext_data_control_device_v1_add_listener(device, &deviceListener, this);
        ext_data_control_source_v1_add_listener(source, &sourceListener, this);
        for (const char* type : TEXT_TYPES)
            ext_data_control_source_v1_offer(source, type);

        isActive = true;
        ext_data_control_device_v1_set_selection(device, source);
        wl_display_roundtrip(display);
    }

    WaylandClipboardOffer::~WaylandClipboardOffer()
    {
        if (source)
            ext_data_control_source_v1_destroy(source);
        if (device)
            ext_data_control_device_v1_destroy(device);
    }

    int WaylandClipboardOffer::getConnection() const
    {
        return wl_display_get_fd(control.ownDisplay.get());
    }

    bool WaylandClipboardOffer::update()
    {
        control.ownDisplay.update();
        return isActive && !wl_display_get_error(control.ownDisplay.get());
    }

    void WaylandClipboardOffer::handleSend(void* data, ext_data_control_source_v1*, const char*, int32_t pipe)
    {
        std::string_view rest   = ((WaylandClipboardOffer*) data)->text;
        pollfd           target = {pipe, POLLOUT, 0};
        fcntl(pipe, F_SETFL, O_NONBLOCK);
        while (!rest.empty() && poll(&target, 1, MAX_WAIT_MS) > 0)
        {
            const ssize_t count = write(pipe, rest.data(), rest.size());
            if (count < 0)
                break;
            rest.remove_prefix(count);
        }
        close(pipe);
    }

    void WaylandClipboardOffer::handleCancelled(void* data, ext_data_control_source_v1*)
    {
        ((WaylandClipboardOffer*) data)->isActive = false;
    }
} // namespace vkBasalt
