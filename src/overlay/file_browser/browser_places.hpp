#pragma once

#include <string>
#include <vector>

namespace vkBasalt
{
    struct BrowserPlace
    {
        std::string name;
        std::string folder;
    };

    // Common folders, and the bookmarks of GTK file managers like Thunar and Nautilus
    std::vector<BrowserPlace> findBrowserPlaces();

    std::string getHomeFolder();

    // Pasted paths can have quotes around them, or be a link like file:///home/me/My%20Folder
    std::string cleanPath(const std::string& text);
} // namespace vkBasalt
