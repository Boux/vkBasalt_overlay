#include "config_serializer.hpp"
#include "config.hpp"
#include "logger.hpp"
#include "shader_folders.hpp"

#include <fstream>
#include <cstdlib>
#include <cstdio>
#include <filesystem>
#include <sys/stat.h>
#include <dirent.h>
#include <algorithm>

namespace vkBasalt
{
    std::string ConfigSerializer::getBaseConfigDir()
    {
        const char* xdgConfig = std::getenv("XDG_CONFIG_HOME");
        if (xdgConfig)
            return std::string(xdgConfig) + "/vkBasalt-overlay";

        const char* home = std::getenv("HOME");
        if (home)
            return std::string(home) + "/.config/vkBasalt-overlay";

        return "";
    }

    std::string ConfigSerializer::getConfigsDir()
    {
        std::string baseDir = getBaseConfigDir();
        if (baseDir.empty())
            return "";
        return baseDir + "/configs";
    }

    std::string ConfigSerializer::getConfigPath(const std::string& configName)
    {
        return getConfigsDir() + "/" + configName + ".conf";
    }

    std::vector<std::string> ConfigSerializer::listConfigs()
    {
        std::vector<std::string> configs;
        std::string dir = getConfigsDir();

        DIR* d = opendir(dir.c_str());
        if (!d)
            return configs;

        struct dirent* entry;
        while ((entry = readdir(d)) != nullptr)
        {
            std::string name = entry->d_name;
            if (name.size() > 5 && name.substr(name.size() - 5) == ".conf")
                configs.push_back(name.substr(0, name.size() - 5));
        }
        closedir(d);

        std::sort(configs.begin(), configs.end());
        return configs;
    }

    // Config::readConfigLine drops spaces and '=' outside of quotes, and everything after a '#'
    static std::string quoteIfNeeded(const std::string& text)
    {
        if (text.find_first_of(" \t#=\"") == std::string::npos)
            return text;

        std::string quoted = "\"";
        for (char c : text)
        {
            if (c == '"' || c == '\\')
                quoted += '\\';
            quoted += c;
        }
        return quoted + "\"";
    }

    static std::string toConfigLine(const std::string& key, const std::string& value)
    {
        return quoteIfNeeded(key) + " = " + quoteIfNeeded(value) + "\n";
    }

    static std::string joinEffects(const std::vector<std::string>& effects)
    {
        std::string result;
        for (size_t i = 0; i < effects.size(); i++)
        {
            if (i > 0)
                result += ":";
            result += effects[i];
        }
        return result;
    }

    void ConfigSerializer::writeEffects(std::ostream& file, const ConfigEffects& config)
    {
        // Group params by effect
        std::map<std::string, std::vector<const ConfigParam*>> paramsByEffect;
        for (const auto& param : config.params)
            paramsByEffect[param.effectName].push_back(&param);

        // Group preprocessor defs by effect
        std::map<std::string, std::vector<const PreprocessorDefinition*>> defsByEffect;
        for (const auto& def : config.preprocessorDefs)
            defsByEffect[def.effectName].push_back(&def);

        // Write params grouped by effect (always prefix with effectName.paramName)
        // Also write effect path before params for each effect
        for (const auto& [effectName, effectParams] : paramsByEffect)
        {
            file << "# " << effectName << "\n";
            // Write effect path if available (for ReShade effects)
            auto pathIt = config.paths.find(effectName);
            if (pathIt != config.paths.end() && !pathIt->second.empty())
                file << toConfigLine(effectName, pathIt->second);
            for (const auto* param : effectParams)
                file << toConfigLine(param->effectName + "." + param->paramName, param->value);
            // Write preprocessor definitions for this effect (format: effectName@MACRO = value)
            auto defsIt = defsByEffect.find(effectName);
            if (defsIt != defsByEffect.end())
            {
                for (const auto* def : defsIt->second)
                    file << toConfigLine(def->effectName + "@" + def->name, def->value);
            }
            file << "\n";
        }

        // Write preprocessor defs for effects that have defs but no params
        for (const auto& [effectName, effectDefs] : defsByEffect)
        {
            if (paramsByEffect.find(effectName) != paramsByEffect.end())
                continue;  // Already written with params
            file << "# " << effectName << "\n";
            auto pathIt = config.paths.find(effectName);
            if (pathIt != config.paths.end() && !pathIt->second.empty())
                file << toConfigLine(effectName, pathIt->second);
            for (const auto* def : effectDefs)
                file << toConfigLine(def->effectName + "@" + def->name, def->value);
            file << "\n";
        }

        // Write paths for effects that have no params or defs but do have paths
        for (const auto& [effectName, path] : config.paths)
        {
            if (!path.empty() &&
                paramsByEffect.find(effectName) == paramsByEffect.end() &&
                defsByEffect.find(effectName) == defsByEffect.end())
            {
                file << "# " << effectName << "\n";
                file << toConfigLine(effectName, path) << "\n";
            }
        }

        // Write effects list (all effects, enabled + disabled)
        file << toConfigLine("effects", joinEffects(config.effects));

        // Write disabled effects if any
        if (!config.disabledEffects.empty())
            file << toConfigLine("disabledEffects", joinEffects(config.disabledEffects));
    }

    void ConfigSerializer::writeConfig(std::ostream& file, const ConfigEffects& effects, bool maskHud, bool effectsBehindHud, bool adjustToColorCorrection)
    {
        writeEffects(file, effects);
        file << toConfigLine("maskHud", maskHud ? "true" : "false");
        file << toConfigLine("effectsBehindHud", effectsBehindHud ? "true" : "false");
        file << toConfigLine("adjustToColorCorrection", adjustToColorCorrection ? "true" : "false");
    }

    bool ConfigSerializer::saveConfig(const std::string& configName, const ConfigEffects& effects, bool maskHud, bool effectsBehindHud, bool adjustToColorCorrection)
    {
        std::string configsDir = getConfigsDir();
        if (configsDir.empty())
        {
            Logger::err("Could not determine configs directory");
            return false;
        }

        mkdir(configsDir.c_str(), 0755);

        std::string filePath = configsDir + "/" + configName + ".conf";
        std::ofstream file(filePath);
        if (!file.is_open())
        {
            Logger::err("Could not open config file for writing: " + filePath);
            return false;
        }

        writeConfig(file, effects, maskHud, effectsBehindHud, adjustToColorCorrection);

        file.close();
        if (!file)
        {
            Logger::err("Could not write config file: " + filePath);
            return false;
        }
        Logger::info("Saved config to: " + filePath);
        return true;
    }

    bool ConfigSerializer::deleteConfig(const std::string& configName)
    {
        std::string configsDir = getConfigsDir();
        if (configsDir.empty())
            return false;

        std::string filePath = getConfigPath(configName);
        if (std::remove(filePath.c_str()) == 0)
        {
            Logger::info("Deleted config: " + filePath);
            replaceDefaultConfig(configName, "");
            return true;
        }
        Logger::err("Failed to delete config: " + filePath);
        return false;
    }

    bool ConfigSerializer::renameConfig(const std::string& configName, const std::string& newName)
    {
        const std::string path    = getConfigPath(configName);
        const std::string newPath = getConfigPath(newName);

        // Renaming a file replaces another one without asking
        std::error_code error;
        const bool      isTaken = std::filesystem::exists(newPath, error);
        if (!isTaken && !error)
            std::filesystem::rename(path, newPath, error);
        if (isTaken || error)
        {
            Logger::err("could not rename " + path + " to " + newPath + ": " + (isTaken ? "it already exists" : error.message()));
            return false;
        }

        Logger::info("renamed config " + configName + " to " + newName);
        replaceDefaultConfig(configName, newName);
        return true;
    }

    std::string ConfigSerializer::getGameDefaultsDir()
    {
        return getBaseConfigDir() + "/game_defaults";
    }

    // Each file only has the name of a config in it
    std::string ConfigSerializer::getDefaultConfigPath(const std::string& gameId)
    {
        return gameId.empty() ? getBaseConfigDir() + "/default_config" : getGameDefaultsDir() + "/" + gameId;
    }

    bool ConfigSerializer::setDefaultConfig(const std::string& configName, const std::string& gameId)
    {
        const std::string path = getDefaultConfigPath(gameId);
        std::error_code   error;
        if (configName.empty())
            return std::filesystem::remove(path, error);

        std::filesystem::create_directories(std::filesystem::path(path).parent_path(), error);
        std::ofstream file(path);
        if (!file.is_open())
        {
            Logger::err("Could not write default config file: " + path);
            return false;
        }

        file << configName;
        file.close();
        Logger::info("Set default config for " + (gameId.empty() ? "all games" : gameId) + ": " + configName);
        return true;
    }

    void ConfigSerializer::replaceDefaultConfig(const std::string& configName, const std::string& newName)
    {
        std::vector<std::string> gameIds = {""};
        std::error_code          error;
        for (const auto& file : std::filesystem::directory_iterator(getGameDefaultsDir(), error))
            gameIds.push_back(file.path().filename().string());

        for (const std::string& gameId : gameIds)
            if (getDefaultConfig(gameId) == configName)
                setDefaultConfig(newName, gameId);
    }

    std::string ConfigSerializer::getDefaultConfig(const std::string& gameId)
    {
        std::ifstream file(getDefaultConfigPath(gameId));
        if (!file.is_open())
            return "";

        std::string configName;
        std::getline(file, configName);
        return configName;
    }

    VkBasaltSettings ConfigSerializer::loadSettings()
    {
        VkBasaltSettings settings;
        std::string baseDir = getBaseConfigDir();
        if (baseDir.empty())
            return settings;

        Config config(baseDir + "/vkBasalt.conf");
        settings.overlayBlockInput = config.getOption<bool>("overlayBlockInput", settings.overlayBlockInput);
        settings.overlayBlockGamepad = config.getOption<bool>("overlayBlockGamepad", settings.overlayBlockGamepad);
        settings.toggleKey = config.getOption<std::string>("toggleKey", settings.toggleKey);
        settings.reloadKey = config.getOption<std::string>("reloadKey", settings.reloadKey);
        settings.overlayKey = config.getOption<std::string>("overlayKey", settings.overlayKey);
        settings.overlayGamepadButtons = config.getOption<std::string>("overlayGamepadButtons", settings.overlayGamepadButtons);
        settings.enableOnLaunch = config.getOption<bool>("enableOnLaunch", settings.enableOnLaunch);
        settings.depthCapture = config.getOption<std::string>("depthCapture", "off") == "on";
        settings.hudDetection = config.getOption<bool>("hudDetection", settings.hudDetection);
        settings.autoApply = config.getOption<bool>("autoApply", settings.autoApply);
        settings.autoApplyDelay = config.getOption<int32_t>("autoApplyDelay", settings.autoApplyDelay);
        settings.showDebugWindow = config.getOption<bool>("showDebugWindow", settings.showDebugWindow);
        settings.frameRecording = config.getOption<bool>("frameRecording", settings.frameRecording);
        settings.seenPatchNotes = config.getOption<std::string>("seenPatchNotes", settings.seenPatchNotes);
        return settings;
    }

    struct SettingsSection
    {
        std::string comment;
        std::vector<std::pair<std::string, std::string>> entries;
    };

    static std::vector<SettingsSection> toSections(const VkBasaltSettings& settings)
    {
        auto boolToString = [](bool value) { return std::string(value ? "true" : "false"); };

        return {
            {"# Overlay settings",
             {{"overlayBlockInput", boolToString(settings.overlayBlockInput)},
              {"overlayBlockGamepad", boolToString(settings.overlayBlockGamepad)},
              {"autoApply", boolToString(settings.autoApply)},
              {"autoApplyDelay", std::to_string(settings.autoApplyDelay)},
              {"seenPatchNotes", settings.seenPatchNotes}}},
            {"# Key bindings",
             {{"toggleKey", settings.toggleKey},
              {"reloadKey", settings.reloadKey},
              {"overlayKey", settings.overlayKey},
              {"overlayGamepadButtons", settings.overlayGamepadButtons}}},
            {"# Startup behavior",
             {{"enableOnLaunch", boolToString(settings.enableOnLaunch)},
              {"depthCapture", settings.depthCapture ? "on" : "off"},
              {"hudDetection", boolToString(settings.hudDetection)}}},
            {"# Debug",
             {{"showDebugWindow", boolToString(settings.showDebugWindow)},
              {"frameRecording", boolToString(settings.frameRecording)}}},
        };
    }

    static std::vector<std::string> readLines(const std::string& path)
    {
        std::vector<std::string> lines;
        std::ifstream file(path);
        std::string line;
        while (std::getline(file, line))
            lines.push_back(line);
        return lines;
    }

    static std::string getLineKey(const std::string& line)
    {
        size_t equals = line.find('=');
        if (equals == std::string::npos)
            return "";

        std::string key = line.substr(0, equals);
        std::erase_if(key, [](char c) { return c == ' ' || c == '\t' || c == '"'; });
        return key;
    }

    // Returns false if no line sets this key
    static bool replaceSetting(std::vector<std::string>& lines, const std::string& key, const std::string& value)
    {
        bool found = false;
        for (auto& line : lines)
        {
            if (getLineKey(line) != key)
                continue;

            size_t comment = line.find('#');
            line = key + " = " + value + (comment == std::string::npos ? "" : " " + line.substr(comment));
            found = true;
        }
        return found;
    }

    bool ConfigSerializer::saveSettings(const VkBasaltSettings& settings)
    {
        std::string baseDir = getBaseConfigDir();
        if (baseDir.empty())
        {
            Logger::err("Could not determine config directory");
            return false;
        }

        mkdir(baseDir.c_str(), 0755);

        std::string configPath = baseDir + "/vkBasalt.conf";
        std::vector<std::string> lines = readLines(configPath);
        if (lines.empty())
            lines.push_back("# vkBasalt configuration");

        for (const auto& section : toSections(settings))
        {
            std::vector<std::string> missingLines;
            for (const auto& [key, value] : section.entries)
                if (!replaceSetting(lines, key, value))
                    missingLines.push_back(key + " = " + value);

            if (missingLines.empty())
                continue;

            lines.push_back("");
            lines.push_back(section.comment);
            lines.insert(lines.end(), missingLines.begin(), missingLines.end());
        }

        std::ofstream file(configPath);
        if (!file.is_open())
        {
            Logger::err("Could not open vkBasalt.conf for writing: " + configPath);
            return false;
        }

        for (const auto& line : lines)
            file << line << "\n";

        file.close();
        Logger::info("Saved settings to: " + configPath);
        return true;
    }

    void ConfigSerializer::ensureConfigExists()
    {
        std::string baseDir = getBaseConfigDir();
        if (baseDir.empty())
            return;

        // Create directory if needed
        mkdir(baseDir.c_str(), 0755);

        std::string configPath = baseDir + "/vkBasalt.conf";

        // Check if file exists
        struct stat st;
        if (stat(configPath.c_str(), &st) == 0)
            return;  // File exists

        // Create with defaults
        VkBasaltSettings defaults;
        saveSettings(defaults);
        Logger::info("Created default vkBasalt.conf");
    }

    ShaderManagerConfig ConfigSerializer::loadShaderManagerConfig()
    {
        ShaderManagerConfig config;
        std::string configPath = getBaseConfigDir() + "/shader_manager.conf";

        std::ifstream file(configPath);
        if (!file.is_open())
        {
            // Config file doesn't exist - set up defaults
            std::string defaultReshadeDir = getBaseConfigDir() + "/reshade";

            // Create directories if they don't exist
            mkdir(defaultReshadeDir.c_str(), 0755);
            mkdir((defaultReshadeDir + "/Shaders").c_str(), 0755);
            mkdir((defaultReshadeDir + "/Textures").c_str(), 0755);

            config.parentDirectories.push_back(defaultReshadeDir);

            // Auto-scan to discover paths
            addShaderFolders(defaultReshadeDir, config);

            // Save the config so it persists
            saveShaderManagerConfig(config);
            Logger::info("Created default shader manager config with reshade directory");
            return config;
        }

        // File exists - parse it (respect user's choices, even if empty)
        std::string line;
        while (std::getline(file, line))
        {
            // Skip comments and empty lines
            size_t start = line.find_first_not_of(" \t");
            if (start == std::string::npos || line[start] == '#')
                continue;

            size_t eq = line.find('=');
            if (eq == std::string::npos)
                continue;

            std::string key = line.substr(0, eq);
            std::string value = line.substr(eq + 1);

            // Trim whitespace
            auto trimWs = [](std::string& s) {
                size_t start = s.find_first_not_of(" \t");
                size_t end = s.find_last_not_of(" \t");
                s = (start == std::string::npos) ? "" : s.substr(start, end - start + 1);
            };
            trimWs(key);
            trimWs(value);

            if (key == "parentDir" && !value.empty())
                config.parentDirectories.push_back(value);
            else if (key == "shaderPath" && !value.empty())
                config.discoveredShaderPaths.push_back(value);
            else if (key == "texturePath" && !value.empty())
                config.discoveredTexturePaths.push_back(value);
        }

        return config;
    }

    bool ConfigSerializer::saveShaderManagerConfig(const ShaderManagerConfig& config)
    {
        std::string baseDir = getBaseConfigDir();
        if (baseDir.empty())
        {
            Logger::err("Could not determine config directory");
            return false;
        }

        mkdir(baseDir.c_str(), 0755);

        std::string configPath = baseDir + "/shader_manager.conf";
        std::ofstream file(configPath);
        if (!file.is_open())
        {
            Logger::err("Could not open shader_manager.conf for writing: " + configPath);
            return false;
        }

        file << "# Shader Manager configuration\n";
        file << "# Parent directories are scanned recursively for Shaders/ and Textures/ subdirs\n\n";

        file << "# Parent directories (user-added)\n";
        for (const auto& dir : config.parentDirectories)
            file << "parentDir = " << dir << "\n";

        file << "\n# Discovered shader paths (auto-generated on scan)\n";
        for (const auto& path : config.discoveredShaderPaths)
            file << "shaderPath = " << path << "\n";

        file << "\n# Discovered texture paths (auto-generated on scan)\n";
        for (const auto& path : config.discoveredTexturePaths)
            file << "texturePath = " << path << "\n";

        file.close();
        Logger::info("Saved shader manager config to: " + configPath);
        return true;
    }

} // namespace vkBasalt
