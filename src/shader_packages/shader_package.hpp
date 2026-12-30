#ifndef SHADER_PACKAGE_HPP_INCLUDED
#define SHADER_PACKAGE_HPP_INCLUDED

#include <string>
#include <vector>

namespace vkBasalt
{
    // An entry of the list that ReShade's installer uses
    struct ShaderPackage
    {
        std::string              name;
        std::string              downloadUrl;
        std::vector<std::string> effectFiles;
        std::vector<std::string> deniedFiles; // ReShade's installer skips these
        bool                     isRequired = false; // Other packages include files from this one
    };

    std::vector<ShaderPackage> readShaderPackages(const std::string& listPath);

    // Unpacks the shaders and textures into the reshade folder next to our configs and adds them to the shader folders.
    // Files that are already there stay as they are, people edit their shaders. Returns an error or an empty string.
    std::string installShaderPackage(const ShaderPackage& package, const std::string& zipPath);

} // namespace vkBasalt

#endif // SHADER_PACKAGE_HPP_INCLUDED
