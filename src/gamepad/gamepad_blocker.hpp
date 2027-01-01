#pragma once

#include <string>
#include <vector>

namespace vkBasalt
{
    // Call every frame while the overlay is open, with the gamepads that the game must not get (see getUsedGamepads).
    // They're given back when they aren't in the list anymore, or if no call arrives for a second.
    void blockGamepads(const std::vector<std::string>& fileNames);

    // When the overlay closes. Waits until the buttons are released, so that the game doesn't react to them
    void unblockGamepads();
} // namespace vkBasalt
