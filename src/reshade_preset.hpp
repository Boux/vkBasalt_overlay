#ifndef RESHADE_PRESET_HPP_INCLUDED
#define RESHADE_PRESET_HPP_INCLUDED

#include <string>
#include <vector>

namespace vkBasalt
{
    class EffectRegistry;

    struct ImportedPreset
    {
        std::string              configName;
        std::string              error;  // Empty if there's a new config
        std::vector<std::string> notes;  // What works differently than in ReShade
    };

    // Makes a new config from a preset of ReShade. Effects without a shader file are in it too, with their values.
    // The HUD settings aren't part of a preset, so they stay as they are in the registry.
    ImportedPreset importReshadePreset(const std::string& path, const EffectRegistry& registry);

} // namespace vkBasalt

#endif // RESHADE_PRESET_HPP_INCLUDED
