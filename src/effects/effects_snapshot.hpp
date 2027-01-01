#pragma once

#include <memory>
#include <string>
#include <vector>

#include "config.hpp"
#include "effect_config.hpp"

namespace vkBasalt
{
    // The effects with all their values at one moment
    struct EffectsSnapshot
    {
        std::string             configName; // In the text field, the config can come from another file
        std::shared_ptr<Config> config;
        Config::Lines           configLines; // Missing effects only have their values there, and saving can remove them

        std::vector<std::string>                         selectedEffects;
        std::vector<std::shared_ptr<const EffectConfig>> effects; // Snapshots share the ones that didn't change

        bool maskHud                 = false;
        bool effectsBehindHud        = true;
        bool adjustToColorCorrection = true;
    };
} // namespace vkBasalt
