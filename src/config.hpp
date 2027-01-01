#ifndef CONFIG_HPP_INCLUDED
#define CONFIG_HPP_INCLUDED
#include <vector>
#include <fstream>
#include <string>
#include <iostream>
#include <vector>
#include <unordered_map>
#include <cstdlib>
#include <filesystem>

#include "vulkan_include.hpp"

namespace vkBasalt
{
    class Config
    {
    public:
        using Lines = std::unordered_map<std::string, std::string>;

        Config();  // Finds and loads vkBasalt.conf
        Config(const std::string& path);  // Loads specific config file
        explicit Config(std::istream& lines);  // A config that isn't saved in a file
        Config(const Config& other);

        // Set a fallback config for options not found in this config
        void setFallback(Config* fallback) { pFallback = fallback; }

        template<typename T>
        T getOption(const std::string& option, const T& defaultValue = {})
        {
            // Check overrides first (in-memory values take precedence)
            auto it = overrides.find(option);
            if (it != overrides.end())
            {
                T result = defaultValue;
                parseOverride(it->second, result);
                return result;
            }

            // Check this config's options
            if (options.find(option) != options.end())
            {
                T result = defaultValue;
                parseOption(option, result);
                return result;
            }

            // Check fallback config if set
            if (pFallback)
                return pFallback->getOption(option, defaultValue);

            return defaultValue;
        }

        // Effect parameter lookup: looks for "effectName.paramName"
        template<typename T>
        T getInstanceOption(const std::string& effectName, const std::string& paramName, const T& defaultValue = {})
        {
            return getOption<T>(effectName + "." + paramName, defaultValue);
        }

        // The lines of one effect in the config file: with '.' its parameters, with '@' its preprocessor definitions
        std::vector<std::pair<std::string, std::string>> getEffectLines(const std::string& effectName, char separator) const;

        // Replaces the lines of an effect with those of an effect in another config. The file only changes when the config is saved.
        void copyEffect(const Config& source, const std::string& sourceName, const std::string& effectName, const std::string& path);

        // To go back to earlier lines later. The file only changes when the config is saved.
        const Lines& getLines() const { return options; }
        void         setLines(const Lines& lines) { options = lines; }

        // In-memory override support (does not modify config file)
        void setOverride(const std::string& option, const std::string& value);
        void clearOverrides();
        bool hasOverrides() const { return !overrides.empty(); }

        // Hot-reload support
        bool        hasConfigChanged();
        void        reload();
        void        updateLastModifiedTime(); // After our own write, otherwise it looks like the user edited the file
        std::string getConfigFilePath() const { return configFilePath; }
        void        followRename(const std::string& oldPath, const std::string& newPath);

        // Get all effect definitions (keys whose values are .fx file paths)
        std::unordered_map<std::string, std::string> getEffectDefinitions() const;

    private:
        Lines                                        options;
        std::unordered_map<std::string, std::string> overrides;  // In-memory overrides
        std::string                                  configFilePath;
        std::filesystem::file_time_type              lastModifiedTime;
        Config*                                      pFallback = nullptr;

        void readConfigLine(std::string line);
        void readConfigFile(std::istream& stream);

        void parseOption(const std::string& option, int32_t& result);
        void parseOption(const std::string& option, uint32_t& result);
        void parseOption(const std::string& option, float& result);
        void parseOption(const std::string& option, bool& result);
        void parseOption(const std::string& option, std::string& result);
        void parseOption(const std::string& option, std::vector<std::string>& result);

        // Parse override value directly from string
        void parseOverride(const std::string& value, int32_t& result);
        void parseOverride(const std::string& value, uint32_t& result);
        void parseOverride(const std::string& value, float& result);
        void parseOverride(const std::string& value, bool& result);
        void parseOverride(const std::string& value, std::string& result);
        void parseOverride(const std::string& value, std::vector<std::string>& result);
    };
} // namespace vkBasalt

#endif // CONFIG_HPP_INCLUDED
