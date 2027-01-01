#include "browser_history.hpp"

#include <filesystem>
#include <fstream>

#include "../../config_serializer.hpp"
#include "../../ini_file.hpp"
#include "../../logger.hpp"

namespace vkBasalt
{
    namespace
    {
        constexpr size_t      MAX_RECENT    = 8;
        constexpr const char* LAST_FOLDER   = "lastFolder.";
        constexpr const char* RECENT_FOLDER = "recentFolder";

        std::string getFilePath()
        {
            return ConfigSerializer::getBaseConfigDir() + "/file_browser.conf";
        }
    } // anonymous namespace

    void BrowserHistory::load()
    {
        recentFolders.clear();
        lastFolders.clear();

        const IniFile::Section options = IniFile::read(getFilePath()).value_or(IniFile()).getSection("");
        for (size_t i = 1; i <= MAX_RECENT; i++)
            if (const auto found = options.find(RECENT_FOLDER + std::to_string(i)); found != options.end())
                recentFolders.push_back(found->second);
        for (const auto& [name, folder] : options)
            if (name.starts_with(LAST_FOLDER))
                lastFolders[name.substr(std::string(LAST_FOLDER).size())] = folder;
    }

    void BrowserHistory::add(const std::string& kind, const std::string& folder)
    {
        lastFolders[kind] = folder;
        std::erase(recentFolders, folder);
        recentFolders.insert(recentFolders.begin(), folder);
        if (recentFolders.size() > MAX_RECENT)
            recentFolders.pop_back();
        save();
    }

    void BrowserHistory::forget(const std::string& folder)
    {
        if (std::erase(recentFolders, folder) > 0)
            save();
    }

    std::string BrowserHistory::getLast(const std::string& kind) const
    {
        const auto found = lastFolders.find(kind);
        return found == lastFolders.end() ? "" : found->second;
    }

    void BrowserHistory::save() const
    {
        std::error_code error;
        std::filesystem::create_directories(ConfigSerializer::getBaseConfigDir(), error);

        std::ofstream file(getFilePath());
        if (!file.is_open())
        {
            Logger::err("Could not open " + getFilePath() + " for writing");
            return;
        }

        for (const auto& [kind, folder] : lastFolders)
            file << LAST_FOLDER << kind << " = " << folder << "\n";
        for (size_t i = 0; i < recentFolders.size(); i++)
            file << RECENT_FOLDER << i + 1 << " = " << recentFolders[i] << "\n";
    }
} // namespace vkBasalt
