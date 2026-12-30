#include "reshade_preset.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <utility>

#include "config_serializer.hpp"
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
            }
            return effects;
        }

        // TODO run the techniques of the preset, ReshadeEffect always runs the first one of the file
        void addTechniqueNote(const PresetEffect& effect, std::vector<std::string>& notes)
        {
            const std::string path = findShaderFile(effect.fileName);
            if (path.empty())
                return;

            const std::vector<std::string> available = testShaderCompilation(effect.fileName, path).techniques;
            if (available.empty() || effect.techniques == std::vector<std::string>{available[0]})
                return;

            std::string wanted;
            for (const auto& technique : effect.techniques)
                wanted += (wanted.empty() ? "" : " and ") + technique;
            notes.push_back(effect.fileName + ": the preset uses " + wanted + ", but only " + available[0] + " can run.");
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

        std::string getFreeConfigName(const std::string& wantedName)
        {
            const std::vector<std::string> configs = ConfigSerializer::listConfigs();

            std::string name = wantedName;
            for (int i = 2; std::find(configs.begin(), configs.end(), name) != configs.end(); i++)
                name = wantedName + " " + std::to_string(i);
            return name;
        }
    } // anonymous namespace

    ImportedPreset importReshadePreset(const std::string& path, const EffectRegistry& registry)
    {
        ImportedPreset result;

        const std::optional<IniFile> preset = IniFile::read(path);
        if (!preset)
        {
            result.error = "Couldn't read " + path;
            return result;
        }
        if (!preset->getSection("").contains("Techniques"))
        {
            result.error = "This file isn't a ReShade preset.";
            return result;
        }

        const std::vector<PresetEffect> effects = getEffects(*preset, result.notes);
        if (effects.empty())
        {
            result.error = "All effects are turned off in this preset.";
            return result;
        }

        std::vector<std::string>            effectNames;
        std::vector<ConfigParam>            parameters;
        std::vector<PreprocessorDefinition> definitions;
        for (const auto& effect : effects)
        {
            const std::string name              = getEffectName(effect.fileName);
            const auto        effectParameters  = getParameters(name, preset->getSection(effect.fileName));
            const auto        effectDefinitions = getDefinitions(name, effect.fileName, *preset);
            effectNames.push_back(name);
            parameters.insert(parameters.end(), effectParameters.begin(), effectParameters.end());
            definitions.insert(definitions.end(), effectDefinitions.begin(), effectDefinitions.end());
            addTechniqueNote(effect, result.notes);
        }

        result.configName  = getFreeConfigName(std::filesystem::path(path).stem().string());
        const bool isSaved = ConfigSerializer::saveConfig(
            result.configName, effectNames, {}, registry.isHudMasked(), registry.showsEffectsBehindHud(), registry.adjustsToColorCorrection(),
            parameters, {}, definitions);
        if (!isSaved)
        {
            result.error = "Couldn't write to " + ConfigSerializer::getConfigsDir();
            return result;
        }

        Logger::info("imported " + path + " with " + std::to_string(effects.size()) + " effects");
        return result;
    }

} // namespace vkBasalt
