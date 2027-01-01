#include "config_effects.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <sstream>

#include "config.hpp"
#include "effects/effect_registry.hpp"
#include "shader_folders.hpp"

namespace vkBasalt
{
    namespace
    {
        void addParameters(ConfigEffects& result, EffectRegistry& registry, const std::string& effectName)
        {
            // Without its shader, the config file is the only place that knows the values of an effect
            const auto effectParams = registry.getParametersForEffect(effectName);
            if (effectParams.empty() && registry.hasEffectFailed(effectName))
                for (const auto& [name, value] : registry.getConfig()->getEffectLines(effectName, '.'))
                    result.params.push_back({effectName, name, value});

            for (const auto* param : effectParams)
            {
                // The base config can set other values for built-in effects, so their defaults are saved too
                if (!param->hasChanged() && !registry.isEffectBuiltIn(effectName))
                    continue;

                // Vectors have a line for each component, like "Color[0]"
                for (const auto& [component, value] : param->serialize())
                    result.params.push_back({effectName, component.empty() ? param->name : component, value});
            }
        }

        void addDefinitions(ConfigEffects& result, EffectRegistry& registry, const std::string& effectName)
        {
            const auto& definitions = registry.getPreprocessorDefs(effectName);
            result.preprocessorDefs.insert(result.preprocessorDefs.end(), definitions.begin(), definitions.end());
            if (definitions.empty() && registry.hasEffectFailed(effectName))
                for (const auto& [name, value] : registry.getConfig()->getEffectLines(effectName, '@'))
                    result.preprocessorDefs.push_back({name, value, value, effectName});
        }

        // The type of built-in effects, the shader file of others
        std::string getPath(const EffectRegistry& registry, const std::string& effectName)
        {
            if (registry.isEffectBuiltIn(effectName))
                return registry.getEffectType(effectName);

            const std::string path = registry.getEffectFilePath(effectName);
            return path.empty() ? registry.getConfig()->getOption<std::string>(effectName) : path;
        }

        // Without the folder if the same file is found that way, because others have their shaders somewhere else
        std::string getPortablePath(const EffectRegistry& registry, const std::string& effectName, const std::string& path)
        {
            if (registry.isEffectMissing(effectName))
                return registry.getMissingFileName(effectName);

            const std::string fileName = std::filesystem::path(path).filename().string();
            return findShaderFile(fileName) == path ? fileName : path;
        }

        // "cas.2" is the second "cas"
        std::string removeNumber(const std::string& name)
        {
            const size_t dot        = name.find_last_of('.');
            const bool   isNumbered = dot != std::string::npos && dot + 1 < name.size()
                                    && std::all_of(name.begin() + dot + 1, name.end(), [](unsigned char c) { return std::isdigit(c); });
            return isNumbered ? name.substr(0, dot) : name;
        }

        bool contains(const std::vector<std::string>& names, const std::string& name)
        {
            return std::find(names.begin(), names.end(), name) != names.end();
        }
    } // anonymous namespace

    ConfigEffects getConfigEffects(EffectRegistry& registry, const std::vector<std::string>& effectNames)
    {
        ConfigEffects result = {.effects = effectNames};
        for (const auto& effectName : effectNames)
        {
            addParameters(result, registry, effectName);
            addDefinitions(result, registry, effectName);
            result.paths[effectName] = getPath(registry, effectName);
            if (!registry.isEffectEnabled(effectName))
                result.disabledEffects.push_back(effectName);
        }
        return result;
    }

    std::string getEffectsText(EffectRegistry& registry, const std::vector<std::string>& effectNames)
    {
        ConfigEffects effects = getConfigEffects(registry, effectNames);
        for (auto& [effectName, path] : effects.paths)
            path = getPortablePath(registry, effectName, path);

        std::ostringstream lines;
        ConfigSerializer::writeEffects(lines, effects);
        return lines.str();
    }

    std::vector<std::string> createEffects(EffectRegistry& registry, std::string text)
    {
        std::erase(text, '\r'); // From Windows programs
        std::istringstream lines(text);
        Config             copied(lines);

        const auto               disabledEffects = copied.getOption<std::vector<std::string>>("disabledEffects");
        std::vector<std::string> usedNames       = registry.getSelectedEffects();
        std::vector<std::string> newNames;
        for (const auto& name : copied.getOption<std::vector<std::string>>("effects"))
        {
            const std::string newName = getFreeEffectName(removeNumber(name), usedNames);
            const std::string path    = copied.getOption<std::string>(name, EffectRegistry::isBuiltInEffect(name) ? name : name + ".fx");
            registry.getConfig()->copyEffect(copied, name, newName, path);
            registry.createEffectFromConfig(newName);
            registry.setEffectEnabled(newName, !contains(disabledEffects, name));
            usedNames.push_back(newName);
            newNames.push_back(newName);
        }
        return newNames;
    }

    std::string getFreeEffectName(const std::string& name, const std::vector<std::string>& usedNames)
    {
        std::string freeName = name;
        for (int i = 2; contains(usedNames, freeName); i++)
            freeName = name + "." + std::to_string(i);
        return freeName;
    }
} // namespace vkBasalt
