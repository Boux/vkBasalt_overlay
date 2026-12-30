#include "wayland_clipboard.hpp"

#include <algorithm>
#include <array>
#include <cerrno>
#include <string_view>

#include <fcntl.h>
#include <unistd.h>

#include <wayland-client.h>

#include "ext-data-control-v1-client-protocol.h"

namespace vkBasalt
{
    constexpr uint32_t MANAGER_VERSION = 1;
    constexpr uint32_t SEAT_VERSION    = 1;

    // The best one first
    constexpr std::array<const char*, 3> TEXT_TYPES = {"text/plain;charset=utf-8", "UTF8_STRING", "text/plain"};

    // If the game itself has the text, it can wait until all of it fits into the pipe before it draws the next frame
    constexpr int PIPE_SIZE = 1024 * 1024;

    const wl_registry_listener WaylandClipboardRead::registryListener = {handleGlobal, [](void*, wl_registry*, uint32_t) {}};
    const wl_callback_listener WaylandClipboardRead::globalsListener  = {handleGlobalsDone};

    const ext_data_control_device_v1_listener WaylandClipboardRead::deviceListener = {
        .data_offer        = handleDataOffer,
        .selection         = handleSelection,
        .finished          = [](void* data, ext_data_control_device_v1*) { ((WaylandClipboardRead*) data)->state = State::Failed; },
        .primary_selection = handlePrimarySelection,
    };
    const ext_data_control_offer_v1_listener WaylandClipboardRead::offerListener = {handleMimeType};

    WaylandClipboardRead::WaylandClipboardRead() : bestTextType(TEXT_TYPES.size())
    {
        wl_display* display = ownDisplay.get();
        if (!display)
        {
            state = State::Failed;
            return;
        }

        registry = wl_display_get_registry(display);
        wl_registry_add_listener(registry, &registryListener, this);
        globalsCallback = wl_display_sync(display);
        wl_callback_add_listener(globalsCallback, &globalsListener, this);
    }

    WaylandClipboardRead::~WaylandClipboardRead()
    {
        if (pipe >= 0)
            close(pipe);
        destroyOffer();
        if (device)
            ext_data_control_device_v1_destroy(device);
        if (manager)
            ext_data_control_manager_v1_destroy(manager);
        if (seat)
            wl_seat_destroy(seat);
        if (globalsCallback)
            wl_callback_destroy(globalsCallback);
        if (registry)
            wl_registry_destroy(registry);
    }

    ClipboardRead::State WaylandClipboardRead::update()
    {
        ownDisplay.update();
        if (state == State::Running && pipe >= 0)
            state = readPipe();
        return state;
    }

    ClipboardRead::State WaylandClipboardRead::readPipe()
    {
        char    buffer[64 * 1024];
        ssize_t count;
        while ((count = read(pipe, buffer, sizeof(buffer))) > 0)
        {
            text.append(buffer, count);
            if (text.size() > MAX_TEXT_SIZE)
                return State::Failed;
        }

        if (count == 0)
            return State::Done;
        return errno == EAGAIN || errno == EINTR ? State::Running : State::Failed;
    }

    void WaylandClipboardRead::startReceiving()
    {
        int ends[2];
        if (pipe2(ends, O_CLOEXEC) != 0)
        {
            state = State::Failed;
            return;
        }

        // Only for our end, the other program can't always handle a pipe that doesn't wait
        fcntl(ends[0], F_SETFL, O_NONBLOCK);
        fcntl(ends[0], F_SETPIPE_SZ, PIPE_SIZE);
        pipe = ends[0];
        ext_data_control_offer_v1_receive(offer, TEXT_TYPES[bestTextType], ends[1]);
        close(ends[1]);
    }

    void WaylandClipboardRead::destroyOffer()
    {
        if (offer)
            ext_data_control_offer_v1_destroy(offer);
        offer        = nullptr;
        bestTextType = TEXT_TYPES.size();
    }

    void WaylandClipboardRead::handleGlobal(void* data, wl_registry* registry, uint32_t name, const char* interface, uint32_t)
    {
        auto*                  self = (WaylandClipboardRead*) data;
        const std::string_view interfaceName(interface);
        if (interfaceName == ext_data_control_manager_v1_interface.name)
            self->manager =
                (ext_data_control_manager_v1*) wl_registry_bind(registry, name, &ext_data_control_manager_v1_interface, MANAGER_VERSION);
        if (interfaceName == wl_seat_interface.name && !self->seat)
            self->seat = (wl_seat*) wl_registry_bind(registry, name, &wl_seat_interface, SEAT_VERSION);
    }

    void WaylandClipboardRead::handleGlobalsDone(void* data, wl_callback* callback, uint32_t)
    {
        auto* self            = (WaylandClipboardRead*) data;
        self->globalsCallback = nullptr;
        wl_callback_destroy(callback);
        if (!self->manager || !self->seat)
        {
            self->state = State::Failed;
            return;
        }

        self->device = ext_data_control_manager_v1_get_data_device(self->manager, self->seat);
        ext_data_control_device_v1_add_listener(self->device, &deviceListener, self);
    }

    // The types of the new offer come next, and then what it's for
    void WaylandClipboardRead::handleDataOffer(void* data, ext_data_control_device_v1*, ext_data_control_offer_v1* newOffer)
    {
        auto* self = (WaylandClipboardRead*) data;
        if (self->pipe >= 0)
        {
            ext_data_control_offer_v1_destroy(newOffer);
            return;
        }

        self->destroyOffer();
        self->offer = newOffer;
        ext_data_control_offer_v1_add_listener(newOffer, &offerListener, self);
    }

    void WaylandClipboardRead::handleMimeType(void* data, ext_data_control_offer_v1*, const char* mimeType)
    {
        auto*      self  = (WaylandClipboardRead*) data;
        const auto found = std::find(TEXT_TYPES.begin(), TEXT_TYPES.end(), std::string_view(mimeType));
        self->bestTextType = std::min<size_t>(self->bestTextType, found - TEXT_TYPES.begin());
    }

    void WaylandClipboardRead::handleSelection(void* data, ext_data_control_device_v1*, ext_data_control_offer_v1* selection)
    {
        auto* self = (WaylandClipboardRead*) data;
        if (self->pipe >= 0)
            return;

        const bool hasText = selection && selection == self->offer && self->bestTextType < TEXT_TYPES.size();
        if (hasText)
            self->startReceiving();
        else
            self->state = State::Done;
    }

    // What the middle mouse button pastes, we don't need that
    void WaylandClipboardRead::handlePrimarySelection(void* data, ext_data_control_device_v1*, ext_data_control_offer_v1* selection)
    {
        auto* self = (WaylandClipboardRead*) data;
        if (selection && selection == self->offer && self->pipe < 0)
            self->destroyOffer();
    }
} // namespace vkBasalt
