#include "clipboard_owner.hpp"

#include "background_thread.hpp"
#include "clipboard_x11.hpp"
#include "logger.hpp"
#include "wayland_clipboard_offer.hpp"

#include <memory>
#include <mutex>
#include <optional>

#include <poll.h>
#include <sys/eventfd.h>
#include <unistd.h>

namespace vkBasalt
{
    struct CopiedText
    {
        std::string text;
        bool        usesWayland;
    };

    // Shared between the game's thread and the thread that answers other programs
    struct OwnerState
    {
        std::mutex                mutex;
        std::thread               thread;
        std::optional<CopiedText> copiedText; // That the thread doesn't know yet
        bool                      exiting = false;
        const int                 wakeUp  = eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);

        ~OwnerState()
        {
            {
                std::lock_guard<std::mutex> l(mutex);
                exiting = true;
            }
            eventfd_write(wakeUp, 1);
            if (thread.joinable())
                thread.join();
            close(wakeUp);
        }
    };

    static std::unique_ptr<ClipboardOffer> makeOffer(const CopiedText& copied)
    {
        // GNOME only shares its clipboard with X11 programs
        std::unique_ptr<ClipboardOffer> offer;
        if (copied.usesWayland)
            offer = std::make_unique<WaylandClipboardOffer>(copied.text);
        if (!offer || !offer->update())
            offer = std::make_unique<X11ClipboardOffer>(copied.text);
        if (!offer->update())
            Logger::warn("couldn't copy text to the clipboard");
        return offer;
    }

    static void waitForWork(const OwnerState& state, const ClipboardOffer* offer)
    {
        pollfd fds[] = {{state.wakeUp, POLLIN, 0}, {offer ? offer->getConnection() : -1, POLLIN, 0}};
        poll(fds, 2, -1);
        eventfd_t count;
        eventfd_read(state.wakeUp, &count);
    }

    static void runOwnerThread(OwnerState& state)
    {
        std::unique_ptr<ClipboardOffer> offer;
        while (true)
        {
            std::optional<CopiedText> copiedText;
            {
                std::lock_guard<std::mutex> l(state.mutex);
                if (state.exiting)
                    return;
                copiedText.swap(state.copiedText);
            }

            // The old offer is destroyed after that, so the clipboard is never empty in between
            if (copiedText)
                offer = makeOffer(*copiedText);
            if (offer && !offer->update())
                offer.reset();
            waitForWork(state, offer.get());
        }
    }

    void offerClipboardText(const std::string& text, bool usesWayland)
    {
        static OwnerState state;

        std::lock_guard<std::mutex> l(state.mutex);
        state.copiedText = {text, usesWayland};
        eventfd_write(state.wakeUp, 1);
        if (!state.thread.joinable())
            state.thread = startBackgroundThread([] { runOwnerThread(state); });
    }
} // namespace vkBasalt
