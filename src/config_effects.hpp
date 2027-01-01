#pragma once

#include <string>
#include <vector>

#include "config_serializer.hpp"

namespace vkBasalt
{
    class EffectRegistry;

    // What a config file needs for these effects, with the values from the registry
    ConfigEffects getConfigEffects(EffectRegistry& registry, const std::vector<std::string>& effectNames);

    // The lines of a config file for these effects, to copy them
    std::string getEffectsText(EffectRegistry& registry, const std::vector<std::string>& effectNames);

    // Creates the effects of such a text in the registry. They get new names if the list of effects already has them.
    // Returns their names, the caller adds them to the list.
    std::vector<std::string> createEffects(EffectRegistry& registry, std::string text);

    // "cas" or, if that's already used, "cas.2"
    std::string getFreeEffectName(const std::string& name, const std::vector<std::string>& usedNames);
} // namespace vkBasalt
