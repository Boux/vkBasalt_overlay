#pragma once

#include <chrono>
#include <memory>
#include <optional>
#include <string>

namespace vkBasalt
{
    class ClipboardRead;
    struct GameWindow;

    class Clipboard
    {
    public:
        Clipboard();
        ~Clipboard();

        void startReading(const GameWindow& gameWindow);
        void setText(const GameWindow& gameWindow, const std::string& text);

        // Call every frame. Returns the text once, some frames after startReading.
        // It's empty if there's no text in the clipboard or if it can't be read.
        std::optional<std::string> takeText();

    private:
        std::unique_ptr<ClipboardRead>        read;
        bool                                  isWaylandRead = false;
        std::chrono::steady_clock::time_point startTime;
    };
} // namespace vkBasalt
