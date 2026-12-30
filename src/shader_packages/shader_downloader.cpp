#include "shader_packages/shader_downloader.hpp"

#include <algorithm>
#include <cstdlib>
#include <filesystem>

#include "logger.hpp"
#include "shader_folders.hpp"
#include "util.hpp"

namespace vkBasalt
{
    namespace
    {
        constexpr const char* LIST_URL = "https://raw.githubusercontent.com/crosire/reshade-shaders/list/EffectPackages.ini";

        // Almost every shader includes this file, it's in the required package
        constexpr const char* COMMON_INCLUDE = "ReShade.fxh";

        std::string createTemporaryFolder()
        {
            std::error_code error;
            std::string     path = (std::filesystem::temp_directory_path(error) / "vkBasalt-XXXXXX").string();
            return mkdtemp(path.data()) ? path : "";
        }

        const ShaderPackage* findPackage(const std::vector<ShaderPackage>& packages, const std::string& fileName)
        {
            const auto hasFile = [&fileName](const ShaderPackage& package) {
                return std::any_of(package.effectFiles.begin(), package.effectFiles.end(), [&fileName](const std::string& file) {
                    return equalsIgnoreCase(file, fileName);
                });
            };
            auto found = std::find_if(packages.begin(), packages.end(), hasFile);
            return found == packages.end() ? nullptr : &*found;
        }

        const ShaderPackage* findRequiredPackage(const std::vector<ShaderPackage>& packages)
        {
            auto found = std::find_if(packages.begin(), packages.end(), [](const ShaderPackage& package) { return package.isRequired; });
            return found == packages.end() ? nullptr : &*found;
        }
    } // anonymous namespace

    // Never destroyed, the game can still draw frames while it exits
    ShaderDownloader& shaderDownloader = *new ShaderDownloader();

    void ShaderDownloader::request(const std::string& fileName)
    {
        if (isRequested(fileName))
            return;
        errors.erase(fileName);
        requests.push_back(fileName);
    }

    bool ShaderDownloader::isRequested(const std::string& fileName) const
    {
        return std::find(requests.begin(), requests.end(), fileName) != requests.end();
    }

    std::string ShaderDownloader::getError(const std::string& fileName) const
    {
        auto found = errors.find(fileName);
        return found == errors.end() ? "" : found->second;
    }

    bool ShaderDownloader::update()
    {
        if (requests.empty())
            return false;

        if (!download)
        {
            startNextDownload();
            return false;
        }

        if (download->update() == Download::State::Running)
            return false;

        const bool hasNewShaders = finishDownload();
        download.reset();
        std::error_code error;
        std::filesystem::remove_all(temporaryFolder, error);
        return hasNewShaders;
    }

    void ShaderDownloader::startNextDownload()
    {
        const std::string& fileName = requests.front();
        package.reset();

        // The package of an earlier request can have this file too
        if (!findShaderFile(fileName).empty())
            return finishRequest("");
        if (packages.empty())
            return start(LIST_URL);

        const ShaderPackage* wantedPackage = findPackage(packages, fileName);
        if (!wantedPackage)
            return finishRequest("ReShade's list of shaders doesn't have " + fileName);

        const ShaderPackage* requiredPackage = findRequiredPackage(packages);
        const bool           needsInclude    = requiredPackage && findShaderFile(COMMON_INCLUDE).empty();
        package                              = needsInclude ? *requiredPackage : *wantedPackage;
        start(package->downloadUrl);
    }

    void ShaderDownloader::start(const std::string& url)
    {
        temporaryFolder = createTemporaryFolder();
        if (temporaryFolder.empty())
            return finishRequest("couldn't create a temporary folder");
        download.emplace(url, temporaryFolder + "/download");
    }

    // Returns true when there are new shaders
    bool ShaderDownloader::finishDownload()
    {
        const std::string path = temporaryFolder + "/download";
        if (download->update() == Download::State::Failed)
        {
            finishRequest(download->getError());
            return false;
        }

        if (!package)
        {
            packages = readShaderPackages(path);
            if (packages.empty())
                finishRequest("couldn't read ReShade's list of shaders");
            return false;
        }

        const std::string error = installShaderPackage(*package, path);
        if (!error.empty())
        {
            finishRequest(error);
            return false;
        }

        // With the required package, the request goes on with the package of the shader
        if (!findPackage({*package}, requests.front()))
        {
            if (findShaderFile(COMMON_INCLUDE).empty())
                finishRequest(package->name + " doesn't have " + COMMON_INCLUDE + " any more");
            return true;
        }

        finishRequest(findShaderFile(requests.front()).empty() ? package->name + " doesn't have " + requests.front() + " any more" : "");
        return true;
    }

    void ShaderDownloader::finishRequest(const std::string& error)
    {
        const std::string fileName = requests.front();
        requests.pop_front();
        if (error.empty())
            return;

        Logger::err("couldn't download " + fileName + ": " + error);
        errors[fileName] = error;
    }

} // namespace vkBasalt
