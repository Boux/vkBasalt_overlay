#include "shader_packages/shader_package.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <filesystem>
#include <fstream>

#include "config_serializer.hpp"
#include "ini_file.hpp"
#include "logger.hpp"
#include "shader_folders.hpp"
#include "shader_packages/zip_file.hpp"
#include "util.hpp"

namespace vkBasalt
{
    namespace
    {
        namespace fs = std::filesystem;

        constexpr std::array<const char*, 2> SHADER_TYPES  = {".fx", ".fxh"};
        constexpr std::array<const char*, 7> TEXTURE_TYPES = {".png", ".jpg", ".jpeg", ".bmp", ".tga", ".dds", ".cube"};

        template<size_t count>
        bool hasType(const fs::path& path, const std::array<const char*, count>& types)
        {
            const std::string type = path.extension().string();
            return std::any_of(types.begin(), types.end(), [&type](const char* other) { return equalsIgnoreCase(type, other); });
        }

        bool containsFile(const std::vector<std::string>& files, const std::string& name)
        {
            return std::any_of(files.begin(), files.end(), [&name](const std::string& file) { return equalsIgnoreCase(file, name); });
        }

        // "SweetFX-master/Shaders/SweetFX/CAS.fx" goes to "Shaders/SweetFX/CAS.fx". Returns an empty path for everything
        // that isn't a shader or a texture, and for paths that lead out of the folder.
        fs::path getTargetPath(const ShaderPackage& package, const std::string& zipPath)
        {
            const fs::path path = zipPath;
            if (path.is_absolute() || zipPath.find('\\') != std::string::npos || std::find(path.begin(), path.end(), "..") != path.end())
                return {};
            if (containsFile(package.deniedFiles, path.filename().string()))
                return {};

            const auto isRoot = [](const fs::path& part) {
                return equalsIgnoreCase(part.string(), "Shaders") || equalsIgnoreCase(part.string(), "Textures");
            };
            auto part = std::find_if(path.begin(), path.end(), isRoot);
            if (part == path.end())
                return {};

            const bool isShader = equalsIgnoreCase(part->string(), "Shaders");
            if (isShader ? !hasType(path, SHADER_TYPES) : !hasType(path, TEXTURE_TYPES))
                return {};

            fs::path target = isShader ? "Shaders" : "Textures";
            for (++part; part != path.end(); ++part)
                target /= *part;
            return target;
        }

        // A full disk or a crash can't leave half a file behind
        bool writeFile(const fs::path& path, const std::string& content)
        {
            std::error_code error;
            fs::create_directories(path.parent_path(), error);

            const fs::path temporaryPath = path.string() + ".part";
            std::ofstream  file(temporaryPath, std::ios::binary);
            file << content;
            file.close();
            if (file)
                fs::rename(temporaryPath, path, error);
            if (file && !error)
                return true;

            fs::remove(temporaryPath, error);
            return false;
        }

        std::string getFolderName(const std::string& packageName)
        {
            std::string name;
            for (char c : packageName)
                if (std::isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '_' || c == ' ' || (c == '.' && !name.empty()))
                    name += c;
            return name;
        }

        bool isInside(const std::string& path, const std::string& directory)
        {
            const fs::path relative = fs::path(path).lexically_relative(directory);
            return !relative.empty() && *relative.begin() != "..";
        }

        void registerFolders(const std::string& packageFolder, const std::string& reshadeFolder)
        {
            ShaderManagerConfig config  = ConfigSerializer::loadShaderManagerConfig();
            auto&               parents = config.parentDirectories;
            if (std::none_of(parents.begin(), parents.end(), [&](const std::string& parent) { return isInside(reshadeFolder, parent); }))
                parents.push_back(reshadeFolder); // Otherwise "Rescan All" loses the package

            addShaderFolders(packageFolder, config);
            ConfigSerializer::saveShaderManagerConfig(config);
        }
    } // anonymous namespace

    std::vector<ShaderPackage> readShaderPackages(const std::string& listPath)
    {
        std::vector<ShaderPackage>   packages;
        const std::optional<IniFile> list = IniFile::read(listPath);
        if (!list)
            return packages;

        for (const auto& [section, entries] : list->getSections())
        {
            ShaderPackage package;
            package.name        = getFolderName(list->getText(section, "PackageName"));
            package.downloadUrl = list->getText(section, "DownloadUrl");
            package.effectFiles = list->getList(section, "EffectFiles");
            package.deniedFiles = list->getList(section, "DenyEffectFiles");
            package.isRequired  = list->getText(section, "Required") == "1";
            if (!package.name.empty() && package.downloadUrl.starts_with("https://"))
                packages.push_back(package);
        }
        return packages;
    }

    std::string installShaderPackage(const ShaderPackage& package, const std::string& zipPath)
    {
        std::optional<ZipFile> zip = ZipFile::open(zipPath);
        if (!zip)
            return "couldn't read the downloaded file";

        const std::string reshadeFolder = ConfigSerializer::getBaseConfigDir() + "/reshade";
        const std::string packageFolder = reshadeFolder + "/" + package.name;

        size_t newFiles = 0;
        for (const auto& entry : zip->getEntries())
        {
            const fs::path target = getTargetPath(package, entry.path);
            const fs::path path   = packageFolder / target;
            if (target.empty() || fs::exists(path))
                continue;

            const std::optional<std::string> content = zip->read(entry);
            if (!content)
                return "couldn't unpack " + entry.path;
            if (!writeFile(path, *content))
                return "couldn't write to " + path.string();
            newFiles++;
        }

        Logger::info("added " + std::to_string(newFiles) + " files to " + packageFolder);
        registerFolders(packageFolder, reshadeFolder);
        return "";
    }

} // namespace vkBasalt
