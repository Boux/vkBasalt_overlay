#pragma once

#include <string>

namespace vkBasalt
{
    // Programs ask for the text when they paste it, also while the game doesn't draw frames, so a thread answers them.
    // The text is gone when the game closes, unless the desktop has a clipboard manager that keeps it.
    void offerClipboardText(const std::string& text, bool usesWayland);
} // namespace vkBasalt
