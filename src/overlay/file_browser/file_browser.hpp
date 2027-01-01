#pragma once

#include <optional>
#include <string>
#include <vector>

#include "browser_history.hpp"
#include "browser_places.hpp"
#include "../../imgui/file_dialog/ImGuiFileDialog.h"

namespace vkBasalt
{
    struct FileRequest
    {
        std::string              owner;      // Who gets the answer
        std::string              kind;       // What's selected. Each kind starts in the last folder it was used in
        std::string              title;
        std::vector<std::string> fileTypes;  // Like ".ini". None: select a folder
        std::string              folder;     // Start here instead of in the last folder, if it's not empty
    };

    // Lets the user select a file or a folder
    class FileBrowser : private IGFD::FileDialog
    {
    public:
        void open(const FileRequest& request);

        // Call it every frame. Returns the path once, when the user selected it
        std::optional<std::string> render(const std::string& owner);

        bool isVisible() const;

        // To a folder or file that was typed or pasted
        void goTo(const std::string& text);

    private:
        void m_DrawHeader() override;
        void m_DrawContent() override;
        bool m_DrawFooter() override;
        void m_SelectableItem(int row, std::shared_ptr<IGFD::FileInfos> pFile, bool isSelected, const char* name, ...) override;

        void renderPath();
        void renderPathField();
        void renderPlaces();
        void renderPlace(const std::string& name, const std::string& folder);
        void openFolder(const std::string& folder);
        void selectFile(const std::string& name);
        void checkFolderChange();
        int  findRowToFocus(const std::string& previousFolder);
        void focusRow();
        void openWithGamepad(const std::shared_ptr<IGFD::FileInfos>& pFile, bool wasSelected);

        std::string               kind;
        std::vector<BrowserPlace> places;
        BrowserHistory            history;
        std::string               shownFolder;
        std::string               error;
        bool                      isTypingPath    = false;
        bool                      showHiddenFiles = false;
        bool                      wasItemActive   = false;  // In the last frame
        int                       rowToFocus      = -1;
        int                       lastFrame       = 0;
    };

    // There's only one, because only one can be open
    FileBrowser& getFileBrowser();
} // namespace vkBasalt
