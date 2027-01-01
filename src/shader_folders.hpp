#ifndef SHADER_FOLDERS_HPP_INCLUDED
#define SHADER_FOLDERS_HPP_INCLUDED

#include <filesystem>
#include <string>
#include <vector>

#include "config_serializer.hpp"

namespace vkBasalt
{
    // Adds the Shaders and Textures folders in this directory and their subfolders to the discovered paths
    void addShaderFolders(const std::string& directory, ShaderManagerConfig& config);

    // Presets and shader packages are made on Windows, so upper and lower case can differ from the real file name.
    // Returns an empty string if no shader folder has this file.
    std::string findShaderFile(const std::string& fileName);

    // Where a shader's includes and textures are searched, in this order. Packages can have different files with the same name, so its own
    // package is first. Subfolders of other packages are last, like in ReShade, because their files are often only for that package.
    std::vector<std::string> getIncludeFolders(const std::string& shaderPath);
    std::vector<std::string> getTextureFolders(const std::string& shaderPath);

    // For an #include that the normal search didn't find. It ignores upper and lower case, and looks for "../ReShade.fxh"
    // in the shader folders too, because ReShade's installer puts all packages into the same one.
    // Returns an empty path if there's no such file.
    std::filesystem::path findIncludedFile(const std::filesystem::path& fileName, const std::filesystem::path& includingFile, const std::vector<std::filesystem::path>& folders);

    // The .fx files of all shader folders
    std::vector<std::string> listShaderFiles();

} // namespace vkBasalt

#endif // SHADER_FOLDERS_HPP_INCLUDED
