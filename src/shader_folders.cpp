#include "shader_folders.hpp"

#include <algorithm>

#include "logger.hpp"
#include "util.hpp"

namespace vkBasalt
{
    namespace
    {
        namespace fs = std::filesystem;

        std::vector<fs::path> listFiles(const fs::path& directory)
        {
            std::error_code       error;
            std::vector<fs::path> files;
            for (const auto& entry : fs::directory_iterator(directory, error))
                if (entry.is_regular_file(error))
                    files.push_back(entry.path());
            return files;
        }

        fs::path findEntry(const fs::path& directory, const fs::path& name)
        {
            std::error_code error;
            if (fs::exists(directory / name, error))
                return directory / name;

            fs::path found;
            for (const auto& entry : fs::directory_iterator(directory, error))
                if (equalsIgnoreCase(entry.path().filename().string(), name.string()) && (found.empty() || entry.path() < found))
                    found = entry.path();
            return found;
        }

        // The compiler knows files by their path, so this has to be the real one and not the one with the wrong case
        fs::path findRealPath(const fs::path& path)
        {
            fs::path realPath;
            for (const auto& name : path.lexically_normal())
            {
                realPath = findEntry(realPath, name);
                if (realPath.empty())
                    return realPath;
            }
            return realPath;
        }

        // The list of discovered paths that a folder belongs to, null if it isn't in a Shaders or Textures folder
        std::vector<std::string>* findPathList(const fs::path& relativePath, ShaderManagerConfig& config)
        {
            std::vector<std::string>* pPaths = nullptr;
            for (const auto& part : relativePath)
            {
                if (equalsIgnoreCase(part.string(), "Shaders"))
                    pPaths = &config.discoveredShaderPaths;
                else if (equalsIgnoreCase(part.string(), "Textures"))
                    pPaths = &config.discoveredTexturePaths;
            }
            return pPaths;
        }

        bool isMainFolder(const fs::path& folder)
        {
            const std::string name = folder.filename().string();
            return equalsIgnoreCase(name, "Shaders") || equalsIgnoreCase(name, "Textures");
        }

        // The folder with the Shaders and Textures folders of a package, empty if this folder isn't in one of them
        fs::path findPackage(fs::path folder)
        {
            while (folder.has_relative_path() && !isMainFolder(folder))
                folder = folder.parent_path();
            return folder.has_relative_path() ? folder.parent_path() : fs::path();
        }

        std::vector<std::string> sortForShader(std::vector<std::string> folders, const std::string& shaderPath)
        {
            const fs::path ownPackage   = findPackage(fs::path(shaderPath).parent_path());
            const auto     otherFolders = std::ranges::stable_partition(folders, [&](const std::string& folder) { return findPackage(folder) == ownPackage; });
            std::ranges::stable_partition(otherFolders, isMainFolder);
            return folders;
        }
    } // anonymous namespace

    void addShaderFolders(const std::string& directory, ShaderManagerConfig& config)
    {
        std::vector<std::string> folders;
        try
        {
            for (const auto& entry : fs::recursive_directory_iterator(directory, fs::directory_options::skip_permission_denied))
                if (entry.is_directory())
                    folders.push_back(entry.path().string());
        }
        catch (const fs::filesystem_error& e)
        {
            Logger::err("couldn't scan " + directory + ": " + e.what());
        }

        // The first folder with a shader wins, so the order can't depend on the file system
        std::sort(folders.begin(), folders.end());
        for (const auto& folder : folders)
        {
            auto* pPaths = findPathList(fs::path(folder).lexically_relative(directory), config);
            if (!pPaths || std::find(pPaths->begin(), pPaths->end(), folder) != pPaths->end())
                continue;

            const std::string name = fs::path(folder).filename().string();
            if (equalsIgnoreCase(name, "Shaders") || equalsIgnoreCase(name, "Textures") || !listFiles(folder).empty())
                pPaths->push_back(folder);
        }
    }

    std::string findShaderFile(const std::string& fileName)
    {
        const std::vector<std::string> folders = ConfigSerializer::loadShaderManagerConfig().discoveredShaderPaths;

        std::error_code error;
        for (const auto& folder : folders)
            if (fs::is_regular_file(folder + "/" + fileName, error))
                return folder + "/" + fileName;

        for (const auto& folder : folders)
            for (const auto& file : listFiles(folder))
                if (equalsIgnoreCase(file.filename().string(), fileName))
                    return file.string();
        return "";
    }

    std::vector<std::string> getIncludeFolders(const std::string& shaderPath)
    {
        return sortForShader(ConfigSerializer::loadShaderManagerConfig().discoveredShaderPaths, shaderPath);
    }

    std::vector<std::string> getTextureFolders(const std::string& shaderPath)
    {
        return sortForShader(ConfigSerializer::loadShaderManagerConfig().discoveredTexturePaths, shaderPath);
    }

    fs::path findIncludedFile(const fs::path& fileName, const fs::path& includingFile, const std::vector<fs::path>& folders)
    {
        fs::path nameWithoutParents;
        for (const auto& part : fileName.lexically_normal())
            if (part != "..")
                nameWithoutParents /= part;

        std::vector<fs::path> candidates = {includingFile.parent_path() / fileName};
        for (const auto& folder : folders)
            candidates.push_back(folder / fileName);
        for (const auto& folder : folders)
            candidates.push_back(folder / nameWithoutParents);

        for (const auto& candidate : candidates)
            if (const fs::path found = findRealPath(candidate); !found.empty())
                return found;
        return {};
    }

    std::vector<std::string> listShaderFiles()
    {
        std::vector<std::string> shaders;
        for (const auto& folder : ConfigSerializer::loadShaderManagerConfig().discoveredShaderPaths)
            for (const auto& file : listFiles(folder))
                if (equalsIgnoreCase(file.extension().string(), ".fx"))
                    shaders.push_back(file.string());
        return shaders;
    }

} // namespace vkBasalt
