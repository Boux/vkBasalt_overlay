#pragma once

#include <string>

namespace vkBasalt
{
    struct RunningGame
    {
        std::string id; // The same every time it's started. Can be used as a file name
        std::string name;
    };

    // The game that loaded the layer
    const RunningGame& getRunningGame();

    std::string getProgramName();
    std::string getGameFolder();
} // namespace vkBasalt
