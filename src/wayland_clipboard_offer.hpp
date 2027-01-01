#pragma once

#include <string>

#include "clipboard_offer.hpp"
#include "wayland_data_control.hpp"

struct ext_data_control_device_v1;
struct ext_data_control_device_v1_listener;
struct ext_data_control_source_v1;
struct ext_data_control_source_v1_listener;

namespace vkBasalt
{
    class WaylandClipboardOffer : public ClipboardOffer
    {
    public:
        explicit WaylandClipboardOffer(const std::string& text);
        ~WaylandClipboardOffer() override;

        WaylandClipboardOffer(const WaylandClipboardOffer&) = delete;
        WaylandClipboardOffer& operator=(const WaylandClipboardOffer&) = delete;

        int  getConnection() const override;
        bool update() override;

    private:
        static const ext_data_control_device_v1_listener deviceListener;
        static const ext_data_control_source_v1_listener sourceListener;

        static void handleSend(void* data, ext_data_control_source_v1* source, const char* mimeType, int32_t pipe);
        static void handleCancelled(void* data, ext_data_control_source_v1* source);

        WaylandDataControl          control;
        ext_data_control_device_v1* device = nullptr;
        ext_data_control_source_v1* source = nullptr;
        std::string                 text;
        bool                        isActive = false;
    };
} // namespace vkBasalt
