#ifndef SHADER_FOLDERS_HPP_INCLUDED
#define SHADER_FOLDERS_HPP_INCLUDED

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

    // The .fx files of all shader folders
    std::vector<std::string> listShaderFiles();

} // namespace vkBasalt

#endif // SHADER_FOLDERS_HPP_INCLUDED
