#pragma once

#include <string>
#include <vector>

namespace vkBasalt
{
    enum class ConfigAction
    {
        NONE,
        LOAD,
        RENAME,
        REMOVE,
        SET_GAME_DEFAULT,
        CLEAR_GAME_DEFAULT,
        SET_DEFAULT,
        CLEAR_DEFAULT,
    };

    struct ConfigRequest
    {
        ConfigAction action = ConfigAction::NONE;
        std::string  newName; // For RENAME
    };

    struct ConfigRow
    {
        std::string name;
        bool        isGameDefault = false;
        bool        isDefault     = false; // For all games
        bool        takesFocus    = false; // In this frame
    };

    // A config in the list, with its menu and the questions before an action. Returns what the user wants to do with it
    ConfigRequest renderConfigRow(const ConfigRow& row, const std::vector<std::string>& allNames);
} // namespace vkBasalt
