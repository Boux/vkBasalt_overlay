#include "file_browser.hpp"

#include <algorithm>
#include <filesystem>

#include "../../imgui/imgui.h"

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

        shownFolder = files.GetCurrentPath();

        // Otherwise the new folder looks empty
        m_FileDialogInternal.searchManager.Clear();
        files.ApplyFilteringOnFileList(m_FileDialogInternal);
    }

    void FileBrowser::m_DrawHeader()
    {
        if (ImGui::IsMouseClicked(ImGuiMouseButton_Left))
            error.clear();
        checkFolderChange();
        if (isTypingPath)
            renderPathField();
        else
            renderPath();

        auto& files = m_FileDialogInternal.fileManager;
        files.DrawDirectoryCreation(m_FileDialogInternal);
        if (ImGui::Checkbox("Show hidden", &showHiddenFiles))
        {
            m_FileDialogInternal.getDialogConfigRef().flags ^= ImGuiFileDialogFlags_DontShowHiddenFiles;
            files.OpenCurrentPath(m_FileDialogInternal);
        }
        ImGui::SameLine();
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
        if (ImGui::BeginChild("Places", ImVec2(PLACES_WIDTH, -m_FileDialogInternal.footerHeight), ImGuiChildFlags_Borders))
            renderPlaces();
        ImGui::EndChild();
        ImGui::SameLine();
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

        if (!error.empty())
            ImGui::TextColored(ERROR_COLOR, "%s", error.c_str());
        else if (isSelected)
            ImGui::Text(description, isFolder ? GetCurrentPath().c_str() : files.fileNameBuffer);
        else
            ImGui::TextDisabled("Select a file");

        ImGui::PushID("Footer");  // Creating a folder also has a "Cancel" button
        ImGui::BeginDisabled(!isSelected);
        const bool isAccepted = ImGui::Button(isFolder ? "Select folder" : "Open", ImVec2(BUTTON_WIDTH, 0)) || m_FileDialogInternal.isOk;
        ImGui::EndDisabled();
        ImGui::SameLine();
        const bool isRefused = ImGui::Button("Cancel", ImVec2(BUTTON_WIDTH, 0)) || (ImGui::IsKeyPressed(ImGuiKey_Escape) && !ImGui::IsAnyItemActive());
        ImGui::PopID();

        m_FileDialogInternal.isOk         = isAccepted;
        m_FileDialogInternal.footerHeight = ImGui::GetCursorPosY() - top;
        if (isAccepted || isRefused)
            ImGui::CloseCurrentPopup();
        return isAccepted || isRefused;
    }

    void FileBrowser::m_SelectableItem(int row, std::shared_ptr<IGFD::FileInfos> pFile, bool isSelected, const char* name, ...)
    {
        // The library uses the file name as a format string, so a "%s" in it would crash the game
        FileDialog::m_SelectableItem(row, pFile, isSelected, "%s", name);
    }
} // namespace vkBasalt
