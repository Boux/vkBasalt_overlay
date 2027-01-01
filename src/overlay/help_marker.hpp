#pragma once

namespace vkBasalt
{
    // A "(?)" for the mouse and the gamepad. Returns whether its help should be shown
    bool renderHelpMarker();

    // One line of a help text, like "A: open or close an effect"
    void renderInputHelp(const char* input, const char* text);
} // namespace vkBasalt
