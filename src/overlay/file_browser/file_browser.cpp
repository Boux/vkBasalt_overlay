#include "file_browser.hpp"

#include <algorithm>
#include <filesystem>

#include "../gamepad_navigation.hpp"
#include "../screen_keyboard/screen_keyboard.hpp"
#include "../../imgui/imgui.h"
#include "../../imgui/imgui_internal.h"

namespace vkBasalt
{
    namespace
    {
        namespace fs = std::filesystem;

        constexpr ImVec4 ERROR_COLOR  = ImVec4(1.0f, 0.4f, 0.4f, 1.0f);
        constexpr ImVec4 FOLDER_COLOR = ImVec4(0.55f, 0.75f, 1.0f, 1.0f);
        constexpr ImVec2 WINDOW_SIZE  = ImVec2(800, 500);
        constexpr ImVec2 MIN_SIZE     = ImVec2(450, 250);
        constexpr float  PLACES_WIDTH = 160.0f;
        constexpr float  BUTTON_WIDTH = 100.0f;

        constexpr ImGuiFileDialogFlags DIALOG_FLAGS = ImGuiFileDialogFlags_Modal | ImGuiFileDialogFlags_HideColumnType | ImGuiFileDialogFlags_DisableQuickPathSelection
                                                      | ImGuiFileDialogFlags_CaseInsensitiveExtentionFiltering | ImGuiFileDialogFlags_NaturalSorting;

        bool canOpenFolder(const std::string& folder)
        {
            std::error_code error;
            fs::directory_iterator(folder, error);
            return !error;
        }

        // {".ini", ".txt"} -> "files{.ini,.txt}"
        std::string getFilter(const std::vector<std::string>& fileTypes)
        {
            std::string filter = "files{";
            for (const std::string& type : fileTypes)
                filter += type + ",";
            filter.back() = '}';
            return filter;
        }

        bool renderFooterButton(const std::string& label)
        {
            const float textWidth = ImGui::CalcTextSize(label.c_str(), nullptr, true).x + 2.0f * ImGui::GetStyle().FramePadding.x;
            return ImGui::Button(label.c_str(), ImVec2(std::max(BUTTON_WIDTH, textWidth), 0));
        }

        // The library creates the window of the list, so this is the only way to let the D-pad go in and out of it
        void flattenNextWindow()
        {
            ImGuiNextWindowData& next = ImGui::GetCurrentContext()->NextWindowData;
            next.HasFlags |= ImGuiNextWindowDataFlags_HasChildFlags;
            next.ChildFlags = ImGuiChildFlags_NavFlattened;
        }
    } // anonymous namespace

    FileBrowser& getFileBrowser()
    {
        static FileBrowser& browser = *new FileBrowser();
        return browser;
    }

    void FileBrowser::open(const FileRequest& request)
    {
        history.load();
        places       = findBrowserPlaces();
        kind         = request.kind;
        isTypingPath = false;
        rowToFocus   = -1;
        error.clear();
        shownFolder.clear();
        SetFileStyle(IGFD_FileStyleByTypeDir, "", FOLDER_COLOR);
        m_FileDialogInternal.fileManager.directoryNameBuffer[0] = '\0';

        const std::string folders[] = {request.folder, history.getLast(kind), getHomeFolder()};
        const auto        start     = std::ranges::find_if(folders, [](const std::string& folder) { return !folder.empty() && canOpenFolder(folder); });
        const bool        isFolder  = request.fileTypes.empty();

        IGFD::FileDialogConfig config;
        config.path  = start == std::end(folders) ? "/" : *start;
        config.flags = DIALOG_FLAGS;
        if (!showHiddenFiles)
            config.flags |= ImGuiFileDialogFlags_DontShowHiddenFiles;
        if (!isFolder)
            config.flags |= ImGuiFileDialogFlags_DisableCreateDirectoryButton;

        Close();
        OpenDialog(request.owner, request.title, isFolder ? nullptr : getFilter(request.fileTypes).c_str(), config);
    }

    std::optional<std::string> FileBrowser::render(const std::string& owner)
    {
        if (!IsOpened(owner))
            return std::nullopt;

        lastFrame = ImGui::GetFrameCount();

        const ImGuiViewport* pViewport = ImGui::GetMainViewport();
        const ImVec2         maxSize   = pViewport->WorkSize;
        ImGui::SetNextWindowPos(pViewport->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
        ImGui::SetNextWindowSize(WINDOW_SIZE, ImGuiCond_FirstUseEver);
        if (!Display(owner, ImGuiWindowFlags_NoCollapse, ImVec2(std::min(MIN_SIZE.x, maxSize.x), std::min(MIN_SIZE.y, maxSize.y)), maxSize))
            return std::nullopt;

        Close();
        if (!IsOk())
            return std::nullopt;

        history.add(kind, shownFolder);
        return m_FileDialogInternal.fileManager.dLGDirectoryMode ? GetCurrentPath() : GetFilePathName(IGFD_ResultMode_KeepInputFile);
    }

    bool FileBrowser::isVisible() const
    {
        return IsOpened() && ImGui::GetFrameCount() - lastFrame <= 1;
    }

    void FileBrowser::goTo(const std::string& text)
    {
        error.clear();

        // A relative path starts in the folder that's shown
        const fs::path  path = fs::path(shownFolder) / cleanPath(text);
        std::error_code ignored;
        const bool      isFolder = fs::is_directory(path, ignored);
        if (!isFolder && !fs::exists(path, ignored))
        {
            error = "Not found: " + path.string();
            history.forget(path.string());
            return;
        }

        const fs::path folder = isFolder ? path : path.parent_path();
        if (!canOpenFolder(folder.string()))
        {
            error = "Can't open " + folder.string();
            return;
        }

        openFolder(folder.string());
        if (!isFolder)
            selectFile(path.filename().string());
    }

    void FileBrowser::openFolder(const std::string& folder)
    {
        auto& files = m_FileDialogInternal.fileManager;
        files.SetCurrentPath(folder);
        files.OpenCurrentPath(m_FileDialogInternal);
        checkFolderChange();
    }

    void FileBrowser::selectFile(const std::string& name)
    {
        auto& files = m_FileDialogInternal.fileManager;
        if (files.dLGDirectoryMode)
            return;

        for (size_t i = 0; i < files.GetFilteredListSize(); i++)
            if (const auto pFile = files.GetFilteredFileAt(i); pFile->fileNameExt == name)
                return files.SelectOrDeselectFileName(m_FileDialogInternal, pFile);
        error = "This type of file can't be used: " + name;
    }

    void FileBrowser::checkFolderChange()
    {
        auto& files = m_FileDialogInternal.fileManager;
        if (files.GetCurrentPath() == shownFolder)
            return;

        const std::string previousFolder = shownFolder;
        shownFolder = files.GetCurrentPath();

        // Otherwise the new folder looks empty
        m_FileDialogInternal.searchManager.Clear();
        files.ApplyFilteringOnFileList(m_FileDialogInternal);
        if (isGamepadInUse())
            rowToFocus = findRowToFocus(previousFolder);
    }

    // The folder that the user comes from, or the first entry after ".."
    int FileBrowser::findRowToFocus(const std::string& previousFolder)
    {
        auto&             files    = m_FileDialogInternal.fileManager;
        const int         count    = static_cast<int>(files.GetFilteredListSize());
        const fs::path    previous = previousFolder;
        const std::string name     = previous.parent_path() == shownFolder ? previous.filename().string() : "";
        for (int row = 0; row < count; row++)
            if (files.GetFilteredFileAt(row)->fileNameExt == name)
                return row;

        const bool hasParent = count > 1 && files.GetFilteredFileAt(0)->fileNameExt == "..";
        return hasParent ? 1 : 0;
    }

    void FileBrowser::m_DrawHeader()
    {
        if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) || isGamepadPressed())
            error.clear();
        checkFolderChange();
        if (isTypingPath)
            renderPathField();
        else
            renderPath();

        auto& files = m_FileDialogInternal.fileManager;
        allowTypingWithA("##DirectoryFileName");
        files.DrawDirectoryCreation(m_FileDialogInternal);
        if (ImGui::Checkbox("Show hidden", &showHiddenFiles))
        {
            m_FileDialogInternal.getDialogConfigRef().flags ^= ImGuiFileDialogFlags_DontShowHiddenFiles;
            files.OpenCurrentPath(m_FileDialogInternal);
        }
        ImGui::SameLine();
        allowTypingWithA("##InputImGuiFileDialogSearchField");
        m_FileDialogInternal.searchManager.DrawSearchBar(m_FileDialogInternal);
    }

    void FileBrowser::renderPath()
    {
        if (ImGui::Button("Edit path"))
            isTypingPath = true;
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Type or paste a path. Ctrl+V also works without this button");

        const float rowEnd = ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x;
        fs::path    folder;
        fs::path    clickedFolder;
        for (const fs::path& part : fs::path(shownFolder))
        {
            folder /= part;
            const float width = ImGui::CalcTextSize(part.c_str()).x + ImGui::GetStyle().FramePadding.x * 2;
            if (ImGui::GetItemRectMax().x + ImGui::GetStyle().ItemSpacing.x + width < rowEnd)
                ImGui::SameLine();
            ImGui::PushID(folder.c_str());
            if (ImGui::Button(part.c_str()))
                clickedFolder = folder;
            ImGui::PopID();
        }
        if (!clickedFolder.empty())
            goTo(clickedFolder.string());
    }

    void FileBrowser::renderPathField()
    {
        auto& files = m_FileDialogInternal.fileManager;
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (!ImGui::IsAnyItemActive())
            ImGui::SetKeyboardFocusHere();
        const bool isEntered = ImGui::InputText("##Path", files.inputPathBuffer, sizeof(files.inputPathBuffer), ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
        if (isEntered)
            goTo(files.inputPathBuffer);
        if (isEntered || ImGui::IsItemDeactivated())
            isTypingPath = false;
    }

    void FileBrowser::m_DrawContent()
    {
        if (ImGui::BeginChild("Places", ImVec2(PLACES_WIDTH, -m_FileDialogInternal.footerHeight), ImGuiChildFlags_Borders | ImGuiChildFlags_NavFlattened))
            renderPlaces();
        ImGui::EndChild();
        ImGui::SameLine();

        // The mouse opened the browser, but now the gamepad is used
        if (isGamepadInUse() && rowToFocus < 0 && !ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows))
            rowToFocus = findRowToFocus("");

        // Rows outside of the window aren't drawn, and can't be focused then
        if (rowToFocus >= 0)
            ImGui::SetNextWindowScroll(ImVec2(0.0f, std::max(rowToFocus * ImGui::GetTextLineHeightWithSpacing() - ImGui::GetContentRegionAvail().y / 2, 0.0f)));
        flattenNextWindow();
        FileDialog::m_DrawContent();
    }

    void FileBrowser::renderPlaces()
    {
        ImGui::TextDisabled("Places");
        for (const BrowserPlace& place : places)
            renderPlace(place.name, place.folder);

        // A click can change the list
        const std::vector<std::string> recentFolders = history.getRecent();
        if (recentFolders.empty())
            return;

        ImGui::Spacing();
        ImGui::TextDisabled("Recent");
        ImGui::PushID("Recent");
        for (const std::string& folder : recentFolders)
            renderPlace(fs::path(folder).filename().string(), folder);
        ImGui::PopID();
    }

    void FileBrowser::renderPlace(const std::string& name, const std::string& folder)
    {
        ImGui::PushID(folder.c_str());
        if (ImGui::Selectable(name.c_str(), folder == shownFolder, ImGuiSelectableFlags_NoAutoClosePopups))
            goTo(folder);
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", folder.c_str());
        ImGui::PopID();
    }

    bool FileBrowser::m_DrawFooter()
    {
        auto&       files       = m_FileDialogInternal.fileManager;
        const float top         = ImGui::GetCursorPosY();
        const bool  isFolder    = files.dLGDirectoryMode;
        const bool  isSelected  = isFolder || files.fileNameBuffer[0] != '\0';
        const char* description = isFolder ? "Folder: %s" : "File: %s";
        const char* acceptLabel = isFolder ? "Select folder" : "Open";

        if (!error.empty())
            ImGui::TextColored(ERROR_COLOR, "%s", error.c_str());
        else if (isSelected)
            ImGui::Text(description, isFolder ? GetCurrentPath().c_str() : files.fileNameBuffer);
        else
            ImGui::TextDisabled("Select a file");

        ImGui::PushID("Footer");  // Creating a folder also has a "Cancel" button
        ImGui::BeginDisabled(!isSelected);
        const bool isClicked = renderFooterButton(isSelected ? addButtonHint(acceptLabel, "Start") : acceptLabel);
        ImGui::EndDisabled();
        ImGui::SameLine();
        const bool isAccepted = isClicked || m_FileDialogInternal.isOk || (isSelected && ImGui::IsKeyPressed(ImGuiKey_GamepadStart, false));
        const bool isRefused  = renderFooterButton(addButtonHint("Cancel", "B")) || (isCancelPressed() && !wasItemActive);  // Otherwise it only leaves the text field
        ImGui::PopID();
        wasItemActive = ImGui::IsAnyItemActive();

        m_FileDialogInternal.isOk         = isAccepted;
        m_FileDialogInternal.footerHeight = ImGui::GetCursorPosY() - top;
        loopNavigation();
        if (isAccepted || isRefused)
            ImGui::CloseCurrentPopup();
        return isAccepted || isRefused;
    }

    void FileBrowser::m_SelectableItem(int row, std::shared_ptr<IGFD::FileInfos> pFile, bool isSelected, const char* name, ...)
    {
        // The library uses the file name as a format string, so a "%s" in it would crash the game
        FileDialog::m_SelectableItem(row, pFile, isSelected, "%s", name);

        if (row == rowToFocus)
            focusRow();
        if (ImGui::GetCurrentContext()->NavActivatePressedId == ImGui::GetItemID())
            openWithGamepad(pFile, isSelected);
    }

    // The row that was just drawn
    void FileBrowser::focusRow()
    {
        ImGui::FocusItem();
        ImGui::SetNavCursorVisible(true);
        rowToFocus = -1;
    }

    // Like a double-click, which the gamepad doesn't have. The library already selected the file with the first press
    void FileBrowser::openWithGamepad(const std::shared_ptr<IGFD::FileInfos>& pFile, bool wasSelected)
    {
        if (!pFile->fileType.isDir())
        {
            m_FileDialogInternal.isOk = wasSelected;
            return;
        }

        auto& files       = m_FileDialogInternal.fileManager;
        files.pathClicked = files.SelectDirectory(pFile);
        if (!files.pathClicked)
            error = "Can't open " + pFile->fileNameExt;
    }
} // namespace vkBasalt
