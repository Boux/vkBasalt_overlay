#ifndef RESHADE_PRESET_HPP_INCLUDED
#define RESHADE_PRESET_HPP_INCLUDED

#include <memory>
#include <string>
#include <vector>

#include "config_serializer.hpp"

namespace vkBasalt
{
    class Config;
    class EffectRegistry;
    class IniFile;

    struct ReshadePreset
    {
        struct Effect
        {
            std::string name;
            bool        isMissing;  // There's no shader file for it
        };

        std::vector<Effect>                 effects;  // The ones that are turned on, in their order
        std::vector<ConfigParam>            parameters;
        std::vector<PreprocessorDefinition> definitions;
        std::vector<std::string>            notes;  // What works differently than in ReShade
    };

    bool          isReshadePreset(const IniFile& ini);
    ReshadePreset readReshadePreset(const IniFile& ini);

    // Effects without a shader file are in the config too, with their values.
    // The HUD settings aren't part of a preset, so they stay as they are in the registry.
    std::shared_ptr<Config> makeUnsavedConfig(const ReshadePreset& preset, const EffectRegistry& registry);

    struct ImportedPreset
    {
        std::string              configName;
        std::string              error;  // Empty if there's a new config
        std::vector<std::string> notes;  // Those of the preset
    };

    // Saves a new config from a preset file, with the name of the file. It has a number if there's already one with that name.
    ImportedPreset importReshadePreset(const std::string& path, const EffectRegistry& registry);

} // namespace vkBasalt

#endif // RESHADE_PRESET_HPP_INCLUDED
