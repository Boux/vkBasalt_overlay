#pragma once

#include <deque>
#include <memory>
#include <optional>
#include <string>

#include "effects/effects_snapshot.hpp"

namespace vkBasalt
{
    class EffectRegistry;

    struct RenamedConfig
    {
        std::string oldName;
        std::string newName;
        std::string oldPath;
        std::string newPath;
    };

    // The steps for undo and redo in the effects window
    class EffectHistory
    {
    public:
        // Adds a step if the user changed something since the last call, otherwise returns false
        bool update(const EffectRegistry& registry, const std::shared_ptr<Config>& config, const std::string& configName);

        // The steps would go back to a file that doesn't exist anymore
        void followRename(const RenamedConfig& renamed);

        // The last step and the next change become one step
        void joinLastStep();

        // The state to go to, nothing if there are no more steps
        std::optional<EffectsSnapshot> undo() { return move(undoSteps, redoSteps); }
        std::optional<EffectsSnapshot> redo() { return move(redoSteps, undoSteps); }

    private:
        std::optional<EffectsSnapshot> current;
        std::deque<EffectsSnapshot>    undoSteps;
        std::deque<EffectsSnapshot>    redoSteps;

        std::optional<EffectsSnapshot> move(std::deque<EffectsSnapshot>& from, std::deque<EffectsSnapshot>& to);
    };
} // namespace vkBasalt
