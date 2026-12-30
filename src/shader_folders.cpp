#include "shader_folders.hpp"

#include <algorithm>
#include <filesystem>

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
