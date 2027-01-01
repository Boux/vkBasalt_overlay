#include "clipboard.hpp"

#include "clipboard_owner.hpp"
#include "clipboard_x11.hpp"
#include "game_window.hpp"
#include "logger.hpp"
#include "wayland_clipboard.hpp"

namespace vkBasalt
{
    constexpr auto MAX_WAIT = std::chrono::seconds(3);

    Clipboard::Clipboard()  = default;
    Clipboard::~Clipboard() = default;

    void Clipboard::startReading(const GameWindow& gameWindow)
    {
        startTime     = std::chrono::steady_clock::now();
        isWaylandRead = usesWaylandInput(gameWindow);
        if (isWaylandRead)
            read = std::make_unique<WaylandClipboardRead>();
        else
            read = std::make_unique<X11ClipboardRead>();
    }

    void Clipboard::setText(const GameWindow& gameWindow, const std::string& text)
    {
        offerClipboardText(text, usesWaylandInput(gameWindow));
    }

    std::optional<std::string> Clipboard::takeText()
    {
        if (!read)
            return std::nullopt;

        const ClipboardRead::State state     = read->update();
        const bool                 isTooLate = std::chrono::steady_clock::now() - startTime > MAX_WAIT;
        if (state == ClipboardRead::State::Running && !isTooLate)
            return std::nullopt;

        // GNOME only shares its clipboard with X11 programs
        if (state == ClipboardRead::State::Failed && isWaylandRead)
        {
            isWaylandRead = false;
            read          = std::make_unique<X11ClipboardRead>();
            return std::nullopt;
        }

        const bool isDone = state == ClipboardRead::State::Done;
        if (!isDone)
            Logger::warn(isTooLate ? "the program with the clipboard didn't answer" : "couldn't read text from the clipboard");

        const std::string text = isDone ? read->getText() : "";
        read.reset();
        return text;
    }
} // namespace vkBasalt
