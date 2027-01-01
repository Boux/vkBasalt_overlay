#include "config.hpp"
#include "config_paths.hpp"

#include <sstream>
#include <locale>
#include <algorithm>
#include <array>
#include <cctype>

namespace vkBasalt
{
    static std::string getUserConfigFile(const char* xdgVariable, const std::string& homeSubdirectory)
    {
        if (const char* xdgDirectory = std::getenv(xdgVariable))
            return std::string(xdgDirectory) + "/vkBasalt-overlay/vkBasalt.conf";
        if (const char* home = std::getenv("HOME"))
            return std::string(home) + homeSubdirectory + "/vkBasalt-overlay/vkBasalt.conf";
        return "";
    }

    Config::Config()
    {
        // Find vkBasalt.conf in standard locations (vkBasalt-overlay fork)
        const std::array<std::string, 5> configPaths = {
            getUserConfigFile("XDG_CONFIG_HOME", "/.config"),
            getUserConfigFile("XDG_DATA_HOME", "/.local/share"),
            std::string(SYSCONFDIR) + "/vkBasalt-overlay.conf",
            std::string(SYSCONFDIR) + "/vkBasalt-overlay/vkBasalt.conf",
            std::string(DATADIR) + "/vkBasalt-overlay/vkBasalt.conf",
        };

        for (const auto& path : configPaths)
        {
            std::ifstream file(path);
            if (file.good())
            {
                Logger::info("base config: " + path);
                configFilePath = path;
                updateLastModifiedTime();
                readConfigFile(file);
                return;
            }
        }

        Logger::err("no vkBasalt.conf found");
    }

    Config::Config(const std::string& path)
    {
        std::ifstream file(path);
        if (!file.good())
        {
            Logger::err("failed to load config: " + path);
            return;
        }

        Logger::info("config: " + path);
        configFilePath = path;
        updateLastModifiedTime();
        readConfigFile(file);
    }

    Config::Config(std::istream& lines)
    {
        readConfigFile(lines);
    }

    Config::Config(const Config& other)
    {
        this->options          = other.options;
        this->overrides        = other.overrides;
        this->configFilePath   = other.configFilePath;
        this->lastModifiedTime = other.lastModifiedTime;
    }

    void Config::updateLastModifiedTime()
    {
        if (configFilePath.empty())
            return;

        std::error_code error;
        auto            modifiedTime = std::filesystem::last_write_time(configFilePath, error);
        if (!error)
            lastModifiedTime = modifiedTime;
    }

    bool Config::hasConfigChanged()
    {
        if (configFilePath.empty())
            return false;

        std::error_code error;
        auto            modifiedTime = std::filesystem::last_write_time(configFilePath, error);
        return !error && modifiedTime != lastModifiedTime;
    }

    void Config::followRename(const std::string& oldPath, const std::string& newPath)
    {
        if (configFilePath == oldPath)
            configFilePath = newPath;
    }

    void Config::reload()
    {
        if (configFilePath.empty())
            return;

        std::ifstream file(configFilePath);
        if (!file.good())
        {
            Logger::err("failed to reload config: " + configFilePath);
            return;
        }

        Logger::info("reloading config: " + configFilePath);
        options.clear();
        updateLastModifiedTime(); // before reading, so that a write in between is noticed
        readConfigFile(file);
    }

    void Config::readConfigFile(std::istream& stream)
    {
        std::string line;
        while (std::getline(stream, line))
            readConfigLine(line);
    }

    void Config::readConfigLine(std::string line)
    {
        std::string key;
        std::string value;
        bool inQuotes    = false;
        bool foundEquals = false;

        auto appendChar = [&key, &value, &foundEquals](const char& c) {
            if (foundEquals)
                value += c;
            else
                key += c;
        };

        for (size_t i = 0; i < line.size(); i++)
        {
            const char c = line[i];
            if (inQuotes)
            {
                bool isEscape = c == '\\' && i + 1 < line.size() && (line[i + 1] == '"' || line[i + 1] == '\\');
                if (isEscape)
                    appendChar(line[++i]);
                else if (c == '"')
                    inQuotes = false;
                else
                    appendChar(c);
                continue;
            }
            switch (c)
            {
                case '#': goto DONE;
                case '"': inQuotes = true; break;
                case '\t':
                case ' ': break;
                case '=': foundEquals = true; break;
                default: appendChar(c); break;
            }
        }

    DONE:
        if (!key.empty() && !value.empty())
        {
            Logger::info(key + " = " + value);
            options[key] = value;
        }
    }

    void Config::parseOption(const std::string& option, int32_t& result)
    {
        auto found = options.find(option);
        if (found != options.end())
        {
            try { result = std::stoi(found->second); }
            catch (...) { Logger::warn("invalid int32_t value for: " + option); }
        }
    }

    void Config::parseOption(const std::string& option, uint32_t& result)
    {
        auto found = options.find(option);
        if (found != options.end())
        {
            try { result = static_cast<uint32_t>(std::stoul(found->second)); }
            catch (...) { Logger::warn("invalid uint32_t value for: " + option); }
        }
    }

    void Config::parseOption(const std::string& option, float& result)
    {
        auto found = options.find(option);
        if (found != options.end())
        {
            std::stringstream ss(found->second);
            ss.imbue(std::locale("C"));
            float value;
            ss >> value;

            if (ss.fail())
            {
                Logger::warn("invalid float value for: " + option);
                return;
            }

            // Check for trailing content (allow optional 'f' suffix)
            std::string rest;
            ss >> rest;
            if (!rest.empty() && rest != "f")
                Logger::warn("invalid float value for: " + option);
            else
                result = value;
        }
    }

    void Config::parseOption(const std::string& option, bool& result)
    {
        auto found = options.find(option);
        if (found != options.end())
        {
            if (found->second == "True" || found->second == "true" || found->second == "1")
                result = true;
            else if (found->second == "False" || found->second == "false" || found->second == "0")
                result = false;
            else
                Logger::warn("invalid bool value for: " + option);
        }
    }

    void Config::parseOption(const std::string& option, std::string& result)
    {
        auto found = options.find(option);
        if (found != options.end())
            result = found->second;
    }

    void Config::parseOption(const std::string& option, std::vector<std::string>& result)
    {
        auto found = options.find(option);
        if (found != options.end())
        {
            result = {};
            std::stringstream ss(found->second);
            std::string item;
            while (std::getline(ss, item, ':'))
                result.push_back(item);
        }
    }

    std::vector<std::pair<std::string, std::string>> Config::getEffectLines(const std::string& effectName, char separator) const
    {
        std::vector<std::pair<std::string, std::string>> lines;
        for (const auto& [key, value] : options)
        {
            // Names of effects can have a separator too: "cas.2.casSharpness" belongs to "cas.2"
            const size_t separatorPosition = key.find_last_of(".@");
            if (separatorPosition == std::string::npos || key[separatorPosition] != separator || key.substr(0, separatorPosition) != effectName)
                continue;
            // "cas.2 = cas" is the type of another effect
            if (std::isdigit(static_cast<unsigned char>(key[separatorPosition + 1])))
                continue;
            lines.emplace_back(key.substr(separatorPosition + 1), value);
        }
        std::sort(lines.begin(), lines.end());
        return lines;
    }

    void Config::copyEffect(const Config& source, const std::string& sourceName, const std::string& effectName, const std::string& path)
    {
        options[effectName] = path;
        for (const char separator : {'.', '@'})
        {
            for (const auto& [name, value] : getEffectLines(effectName, separator))
                options.erase(effectName + separator + name);
            for (const auto& [name, value] : source.getEffectLines(sourceName, separator))
                options[effectName + separator + name] = value;
        }
    }

    void Config::setOverride(const std::string& option, const std::string& value)
    {
        overrides[option] = value;
    }

    void Config::clearOverrides()
    {
        overrides.clear();
    }

    void Config::parseOverride(const std::string& value, int32_t& result)
    {
        try { result = std::stoi(value); }
        catch (...) { Logger::warn("invalid int32_t override value"); }
    }

    void Config::parseOverride(const std::string& value, uint32_t& result)
    {
        try { result = static_cast<uint32_t>(std::stoul(value)); }
        catch (...) { Logger::warn("invalid uint32_t override value"); }
    }

    void Config::parseOverride(const std::string& value, float& result)
    {
        std::stringstream ss(value);
        ss.imbue(std::locale("C"));
        float parsed;
        ss >> parsed;
        if (!ss.fail())
            result = parsed;
        else
            Logger::warn("invalid float override value");
    }

    void Config::parseOverride(const std::string& value, bool& result)
    {
        if (value == "True" || value == "true" || value == "1")
            result = true;
        else if (value == "False" || value == "false" || value == "0")
            result = false;
        else
            Logger::warn("invalid bool override value");
    }

    void Config::parseOverride(const std::string& value, std::string& result)
    {
        result = value;
    }

    void Config::parseOverride(const std::string& value, std::vector<std::string>& result)
    {
        result = {};
        std::stringstream ss(value);
        std::string item;
        while (std::getline(ss, item, ':'))
            result.push_back(item);
    }

    std::unordered_map<std::string, std::string> Config::getEffectDefinitions() const
    {
        std::unordered_map<std::string, std::string> effects;
        for (const auto& [key, value] : options)
        {
            if (value.size() >= 3 && value.substr(value.size() - 3) == ".fx")
                effects[key] = value;
        }
        return effects;
    }

} // namespace vkBasalt
