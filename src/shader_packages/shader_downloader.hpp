#ifndef SHADER_DOWNLOADER_HPP_INCLUDED
#define SHADER_DOWNLOADER_HPP_INCLUDED

#include <deque>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "shader_packages/download.hpp"
#include "shader_packages/shader_package.hpp"

namespace vkBasalt
{
    // Finds missing shader files in the packages that ReShade's installer offers. Goes online only after a request
    class ShaderDownloader
    {
    public:
        // fileName: e.g. "Clarity.fx"
        void request(const std::string& fileName);

        // Call this every frame. Returns true when there are new shaders
        bool update();

        bool isRequested(const std::string& fileName) const;

        // Why the last request for this file didn't work, empty if there's no error
        std::string getError(const std::string& fileName) const;

    private:
        std::deque<std::string>            requests; // The first one is being downloaded
        std::map<std::string, std::string> errors;
        std::vector<ShaderPackage>         packages; // Empty until the list is downloaded
        std::optional<ShaderPackage>       package;  // What is being downloaded, empty for the list
        std::optional<Download>            download;
        std::string                        temporaryFolder;

        void startNextDownload();
        void start(const std::string& url);
        bool finishDownload();
        void finishRequest(const std::string& error);
    };

    extern ShaderDownloader& shaderDownloader;

} // namespace vkBasalt

#endif // SHADER_DOWNLOADER_HPP_INCLUDED
