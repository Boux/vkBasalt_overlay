#include "browser_places.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>

#include "../../config_serializer.hpp"
#include "../../ini_file.hpp"
#include "../../util.hpp"

namespace vkBasalt
{
    namespace
    {
        namespace fs = std::filesystem;

        constexpr std::string_view FILE_LINK = "file://";

        std::string getConfigFolder()
        {
            const char* folder = std::getenv("XDG_CONFIG_HOME");
            return folder ? folder : getHomeFolder() + "/.config";
        }

        // "%20" is a space
        std::string decodeLink(const std::string& link)
        {
            std::string path;
            for (size_t i = 0; i < link.size(); i++)
            {
                const bool isEncoded = link[i] == '%' && i + 2 < link.size() && std::isxdigit((unsigned char) link[i + 1]) && std::isxdigit((unsigned char) link[i + 2]);
                path += isEncoded ? (char) std::stoi(link.substr(i + 1, 2), nullptr, 16) : link[i];
                i += isEncoded ? 2 : 0;
            }
            return path;
        }

        // Its name depends on the user's language
        std::string getDownloadsFolder()
        {
            const std::optional<IniFile> folders = IniFile::read(getConfigFolder() + "/user-dirs.dirs");
            const std::string            folder  = folders ? cleanPath(folders->getText("", "XDG_DOWNLOAD_DIR")) : "";
            return folder.empty() ? getHomeFolder() + "/Downloads" : folder;
        }

        std::string getGameFolder()
        {
            if (const char* folder = std::getenv("STEAM_COMPAT_INSTALL_PATH"))
                return folder;

            std::error_code error;
            return fs::current_path(error).string();
        }

        std::vector<BrowserPlace> readBookmarks()
        {
            std::vector<BrowserPlace> bookmarks;
            std::ifstream             file(getConfigFolder() + "/gtk-3.0/bookmarks");
            for (std::string line; std::getline(file, line);)
            {
                if (!line.starts_with(FILE_LINK))
                    continue;

                const size_t      space  = line.find(' ');
                const std::string folder = cleanPath(line.substr(0, space));
                bookmarks.push_back({space == std::string::npos ? fs::path(folder).filename().string() : trim(line.substr(space)), folder});
            }
            return bookmarks;
        }
    } // anonymous namespace

    std::string getHomeFolder()
    {
        const char* home = std::getenv("HOME");
        return home ? home : "/";
    }

    std::string cleanPath(const std::string& text)
    {
        std::string path = trim(text.substr(0, text.find_first_of("\r\n")));
        if (path.size() > 1 && (path.front() == '"' || path.front() == '\'') && path.back() == path.front())
            path = path.substr(1, path.size() - 2);
        if (path.starts_with(FILE_LINK))
            path = decodeLink(path.substr(FILE_LINK.size()));
        if (path.starts_with("$HOME"))
            path.replace(0, 5, getHomeFolder());
        if (path == "~" || path.starts_with("~/"))
            path.replace(0, 1, getHomeFolder());
        while (path.size() > 1 && path.back() == '/')
            path.pop_back();
        return path;
    }

    std::vector<BrowserPlace> findBrowserPlaces()
    {
        const BrowserPlace commonPlaces[] = {
            {"Home", getHomeFolder()},
            {"Downloads", getDownloadsFolder()},
            {"Game folder", getGameFolder()},
            {"vkBasalt folder", ConfigSerializer::getBaseConfigDir()},
        };

        std::vector<BrowserPlace> places;
        std::ranges::copy_if(commonPlaces, std::back_inserter(places), [&](const BrowserPlace& place) {
            std::error_code error;
            return fs::is_directory(place.folder, error);
        });

        // They aren't checked, because they can be on a network drive that doesn't answer
        std::ranges::copy(readBookmarks(), std::back_inserter(places));
        return places;
    }
} // namespace vkBasalt
