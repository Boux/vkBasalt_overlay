#include "running_game.hpp"

#include <charconv>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>

#include "logger.hpp"
#include "util.hpp"

namespace vkBasalt
{
    namespace
    {
        constexpr const char* WINDOWS_PROGRAM = ".exe";
        constexpr const char* STEAM_LIBRARY   = "/steamapps/";

        bool isWindowsProgram(const std::string& path)
        {
            const size_t length = std::strlen(WINDOWS_PROGRAM);
            return path.size() > length && equalsIgnoreCase(path.substr(path.size() - length), WINDOWS_PROGRAM);
        }

        // Empty for games that weren't started by Steam.
        // Shortcuts to other programs have none or one that doesn't fit, and all games of a launcher would share it.
        std::string getSteamId()
        {
            const char* text = std::getenv("SteamAppId");
            if (!text)
                return "";

            int32_t     id     = 0;
            const char* end    = text + std::strlen(text);
            const auto  result = std::from_chars(text, end, id);
            return result.ec == std::errc() && result.ptr == end && id > 0 ? std::to_string(id) : "";
        }

        // Steam has a file for each installed game, with lines like "name" "Hollow Knight: Silksong"
        std::string findSteamName(const std::string& steamId)
        {
            const std::string folder  = getGameFolder();
            const size_t      library = folder.find(STEAM_LIBRARY);
            if (library == std::string::npos)
                return "";

            std::ifstream file(folder.substr(0, library) + STEAM_LIBRARY + "appmanifest_" + steamId + ".acf");
            for (std::string line; std::getline(file, line);)
            {
                constexpr const char* KEY = "\"name\"";
                line = trim(line);
                if (!line.starts_with(KEY))
                    continue;

                const std::string value = trim(line.substr(std::strlen(KEY)));
                return value.size() > 2 ? value.substr(1, value.size() - 2) : "";
            }
            return "";
        }

        RunningGame findRunningGame()
        {
            const std::string program = getProgramName();
            const std::string steamId = getSteamId();
            if (steamId.empty())
                return {program, program};

            const std::string steamName = findSteamName(steamId);
            return {steamId, steamName.empty() ? program : steamName};
        }
    } // anonymous namespace

    const RunningGame& getRunningGame()
    {
        static const RunningGame& game = *new RunningGame(findRunningGame()); // Never destroyed, see basalt.cpp
        return game;
    }

    std::string getProgramName()
    {
        // With Wine, the program itself is Wine. The name in /proc/self/comm is cut at 15 letters, and games can change it
        std::ifstream arguments("/proc/self/cmdline");
        for (std::string argument; std::getline(arguments, argument, '\0');)
            if (isWindowsProgram(argument))
                return argument.substr(argument.find_last_of("/\\") + 1);

        std::error_code   error;
        const std::string name = std::filesystem::read_symlink("/proc/self/exe", error).filename().string();
        return name.empty() ? "unknown" : name;
    }

    std::string getGameFolder()
    {
        if (const char* folder = std::getenv("STEAM_COMPAT_INSTALL_PATH"))
            return folder;

        std::error_code error;
        return std::filesystem::current_path(error).string();
    }
} // namespace vkBasalt
