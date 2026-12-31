#include "reshade_preset.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <utility>

#include "config.hpp"
#include "effects/effect_registry.hpp"
#include "ini_file.hpp"
#include "logger.hpp"
#include "reshade_parser.hpp"
#include "shader_folders.hpp"

namespace vkBasalt
{
    namespace
    {
        constexpr const char* DEFINITIONS_KEY = "PreprocessorDefinitions";

        struct PresetEffect
        {
            std::string              fileName; // Also the name of the section with its values
            std::vector<std::string> techniques;
            bool                     isSplit = false; // If other effects run between its techniques
        };

        // The name of each technique in the installed shaders and the files that have it
        using TechniqueFiles = std::multimap<std::string, std::string>;

        bool isIdentifierCharacter(char c)
        {
            return std::isalnum(static_cast<unsigned char>(c)) || c == '_';
        }

        std::vector<std::string> findTechniques(const std::string& shaderPath)
        {
            std::ifstream     file(shaderPath);
            std::stringstream content;
            content << file.rdbuf();

            std::vector<std::string> techniques;
            std::string              word, previousWord;
            for (char c : content.str())
            {
                if (isIdentifierCharacter(c))
                {
                    word += c;
                    continue;
                }
                if (word.empty())
                    continue;
                if (previousWord == "technique")
                    techniques.push_back(word);
                previousWord = std::exchange(word, "");
            }
            return techniques;
        }

        TechniqueFiles listInstalledTechniques()
        {
            TechniqueFiles files;
            for (const auto& path : listShaderFiles())
                for (const auto& technique : findTechniques(path))
                    files.emplace(technique, std::filesystem::path(path).filename().string());
            return files;
        }

        // Older presets only have the names of the techniques.
        // Returns an empty string if the file isn't known.
        std::string findFileName(const std::string& technique, const IniFile& preset, const TechniqueFiles& installed)
        {
            const auto hasSection = [&preset](const auto& entry) { return preset.getSections().contains(entry.second); };

            auto [first, last] = installed.equal_range(technique);
            auto found         = std::find_if(first, last, hasSection);
            if (found != last)
                return found->second;
            if (preset.getSections().contains(technique + ".fx"))
                return technique + ".fx";
            return first == last ? "" : first->second;
        }

        // The techniques that are turned on, in the order that ReShade runs them
        std::vector<std::string> getSortedTechniques(const IniFile& preset)
        {
            std::vector<std::string>       techniques = preset.getList("", "Techniques");
            const std::vector<std::string> sorting    = preset.getList("", "TechniqueSorting");

            const auto getPosition = [&sorting](const std::string& technique) {
                auto found = std::find(sorting.begin(), sorting.end(), technique);
                if (found == sorting.end())
                    found = std::find(sorting.begin(), sorting.end(), technique.substr(0, technique.find('@')));
                return found - sorting.begin();
            };
            std::stable_sort(techniques.begin(), techniques.end(), [&getPosition](const std::string& a, const std::string& b) {
                return getPosition(a) < getPosition(b);
            });
            return techniques;
        }

        std::vector<PresetEffect> getEffects(const IniFile& preset, std::vector<std::string>& notes)
        {
            const std::vector<std::string> techniques = getSortedTechniques(preset);

            const bool     isOldPreset = std::any_of(techniques.begin(), techniques.end(), [](const std::string& t) { return t.find('@') == std::string::npos; });
            TechniqueFiles installed   = isOldPreset ? listInstalledTechniques() : TechniqueFiles();

            std::vector<PresetEffect> effects;
            for (const auto& entry : techniques)
            {
                const size_t      at        = entry.find('@');
                const std::string technique = entry.substr(0, at);
                std::string       fileName  = at == std::string::npos ? findFileName(technique, preset, installed) : entry.substr(at + 1);
                if (fileName.empty())
                {
                    notes.push_back("The preset doesn't say which file " + technique + " is in, so its values are missing.");
                    fileName = technique + ".fx";
                }

                auto known = std::find_if(effects.begin(), effects.end(), [&fileName](const PresetEffect& e) { return e.fileName == fileName; });
                if (known == effects.end())
                    known = effects.insert(effects.end(), {fileName, {}});
                known->techniques.push_back(technique);
                known->isSplit |= known + 1 != effects.end();
            }
            return effects;
        }

        // Files with only one technique don't need this. The user can still download the ones that are missing.
        std::vector<ConfigParam> getTechniques(const std::string& effectName, const PresetEffect& effect, std::vector<std::string>& notes)
        {
            // TODO effects like UIMask need this: their first technique saves the image, and the last one puts parts of it back
            if (effect.isSplit)
                notes.push_back(effect.fileName + ": the preset runs other effects between its techniques. Here they all run right after each other.");

            const std::string            path      = findShaderFile(effect.fileName);
            const std::vector<Technique> available = path.empty() ? std::vector<Technique>() : testShaderCompilation(effect.fileName, path).techniques;
            for (const auto& wanted : effect.techniques)
            {
                const bool isKnown = std::any_of(available.begin(), available.end(), [&wanted](const Technique& t) { return t.name == wanted; });
                if (!available.empty() && !isKnown)
                    notes.push_back(effect.fileName + ": the preset uses " + wanted + ", but your version of the file doesn't have it.");
            }
            if (available.size() == 1)
                return {};
            return {{effectName, TechniquesParam::NAME, TechniquesParam::toText(effect.techniques)}};
        }

        std::string getEffectName(const std::string& fileName)
        {
            return std::filesystem::path(fileName).stem().string();
        }

        std::vector<ConfigParam> getParameters(const std::string& effectName, const IniFile::Section& section)
        {
            std::vector<ConfigParam> parameters;
            for (const auto& [name, text] : section)
            {
                if (name == DEFINITIONS_KEY)
                    continue;

                const std::vector<std::string> values = IniFile::splitList(text);
                for (size_t i = 0; i < values.size(); i++)
                    parameters.push_back({effectName, values.size() == 1 ? name : name + "[" + std::to_string(i) + "]", values[i]});
            }
            return parameters;
        }

        std::vector<PreprocessorDefinition> getDefinitions(const std::string& effectName, const std::string& section, const IniFile& preset)
        {
            // The ones of the effect replace the ones for all effects
            std::map<std::string, std::string> values;
            for (const auto& sectionName : {std::string(), section})
            {
                for (const auto& definition : preset.getList(sectionName, DEFINITIONS_KEY))
                {
                    const size_t equals = definition.find('=');
                    if (equals != std::string::npos)
                        values[definition.substr(0, equals)] = definition.substr(equals + 1);
                }
            }

            std::vector<PreprocessorDefinition> definitions;
            for (const auto& [name, value] : values)
                definitions.push_back({.name = name, .value = value, .defaultValue = value, .effectName = effectName});
            return definitions;
        }

        std::vector<std::string> getEffectNames(const ReshadePreset& preset)
        {
            std::vector<std::string> names;
            for (const auto& effect : preset.effects)
                names.push_back(effect.name);
            return names;
        }

        std::string getFreeConfigName(const std::string& wantedName)
        {
            const std::vector<std::string> configs = ConfigSerializer::listConfigs();

            std::string name = wantedName;
            for (int i = 2; std::find(configs.begin(), configs.end(), name) != configs.end(); i++)
                name = wantedName + " " + std::to_string(i);
            return name;
        }
    } // anonymous namespace

    bool isReshadePreset(const IniFile& ini)
    {
        return ini.getSection("").contains("Techniques");
    }

    ReshadePreset readReshadePreset(const IniFile& ini)
    {
        ReshadePreset preset;
        for (const auto& effect : getEffects(ini, preset.notes))
        {
            const std::string name        = getEffectName(effect.fileName);
            const auto        parameters  = getParameters(name, ini.getSection(effect.fileName));
            const auto        definitions = getDefinitions(name, effect.fileName, ini);
            const auto        techniques  = getTechniques(name, effect, preset.notes);
            preset.effects.push_back({name, findShaderFile(effect.fileName).empty()});
            preset.parameters.insert(preset.parameters.end(), techniques.begin(), techniques.end());
            preset.parameters.insert(preset.parameters.end(), parameters.begin(), parameters.end());
            preset.definitions.insert(preset.definitions.end(), definitions.begin(), definitions.end());
        }
        return preset;
    }

    std::shared_ptr<Config> makeUnsavedConfig(const ReshadePreset& preset, const EffectRegistry& registry)
    {
        std::stringstream lines;
        ConfigSerializer::writeConfig(
            lines, getEffectNames(preset), {}, registry.isHudMasked(), registry.showsEffectsBehindHud(), registry.adjustsToColorCorrection(),
            preset.parameters, {}, preset.definitions);
        return std::make_shared<Config>(lines);
    }

    ImportedPreset importReshadePreset(const std::string& path, const EffectRegistry& registry)
    {
        const std::optional<IniFile> ini = IniFile::read(path);
        if (!ini)
            return {.error = "Couldn't read " + path};
        if (!isReshadePreset(*ini))
            return {.error = "This file isn't a ReShade preset."};

        const ReshadePreset preset = readReshadePreset(*ini);
        if (preset.effects.empty())
            return {.error = "All effects are turned off in this preset."};

        const std::string configName = getFreeConfigName(std::filesystem::path(path).stem().string());
        const bool        isSaved    = ConfigSerializer::saveConfig(
            configName, getEffectNames(preset), {}, registry.isHudMasked(), registry.showsEffectsBehindHud(), registry.adjustsToColorCorrection(),
            preset.parameters, {}, preset.definitions);
        if (!isSaved)
            return {.error = "Couldn't write to " + ConfigSerializer::getConfigsDir()};

        Logger::info("imported a preset with " + std::to_string(preset.effects.size()) + " effects as " + configName);
        return {.configName = configName, .notes = preset.notes};
    }

} // namespace vkBasalt
