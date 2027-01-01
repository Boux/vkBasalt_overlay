#pragma once

#include <map>
#include <string>
#include <vector>

namespace vkBasalt
{
    // The folders that the user selected something in, for all games (file_browser.conf)
    class BrowserHistory
    {
    public:
        // Another game can have changed the file
        void load();

        // kind: what was selected there, like "preset"
        void add(const std::string& kind, const std::string& folder);
        void forget(const std::string& folder);

        // Empty if there's none
        std::string getLast(const std::string& kind) const;

        // Newest first
        const std::vector<std::string>& getRecent() const { return recentFolders; }

    private:
        void save() const;

        std::vector<std::string>           recentFolders;
        std::map<std::string, std::string> lastFolders;  // Of each kind
    };
} // namespace vkBasalt
