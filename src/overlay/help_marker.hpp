#pragma once

namespace vkBasalt
{
    // A "(?)" for the mouse and the gamepad. Returns whether its help should be shown
    bool renderHelpMarker();

    // One line of a help text, like "A: open or close an effect"
    void renderInputHelp(const char* input, const char* text);

    // A small window in the corner of the screen, on top of everything
    void beginCornerHelp();
    void endCornerHelp();
} // namespace vkBasalt
