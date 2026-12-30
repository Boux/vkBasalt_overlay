#pragma once

#include <cstddef>
#include <string>

namespace vkBasalt
{
    // Gets the text that was copied last, in any program.
    // That program can be the game itself, so waiting for its answer would block the game forever.
    class ClipboardRead
    {
    public:
        enum class State
        {
            Running,
            Done,  // The text is empty if something else was copied
            Failed,
        };

        static constexpr size_t MAX_TEXT_SIZE = 4 * 1024 * 1024;

        virtual ~ClipboardRead() = default;

        // Call every frame until it's no longer running
        virtual State update() = 0;

        const std::string& getText() const { return text; }

    protected:
        std::string text;
    };
} // namespace vkBasalt
