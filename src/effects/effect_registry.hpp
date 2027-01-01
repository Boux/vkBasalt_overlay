#ifndef EFFECT_REGISTRY_HPP_INCLUDED
#define EFFECT_REGISTRY_HPP_INCLUDED

#include <string>
#include <vector>
#include <unordered_map>
#include <map>
#include <memory>
#include <mutex>
#include <stdexcept>

#include "effect_config.hpp"
#include "config.hpp"
#include "effects_snapshot.hpp"

namespace vkBasalt
{
    // EffectRegistry is the single source of truth for all effect configurations.
    // UI reads/writes here, rendering reads from here.
    class EffectRegistry
    {
    public:
        // Initialize registry from config file
        void initialize(Config* pConfig);

        // Get all effect configs (enabled + disabled)
        const std::vector<EffectConfig>& getAllEffects() const { return effects; }

        // Get only enabled effects (for rendering) - returns pointers to avoid copying
        std::vector<const EffectConfig*> getEnabledEffects() const;

        // Get all parameters from all effects (for UI)
        std::vector<std::unique_ptr<EffectParam>> getAllParameters() const;

        // Toggle effect enabled state
        void setEffectEnabled(const std::string& effectName, bool enabled);

        // Get enabled state for a specific effect
        bool isEffectEnabled(const std::string& effectName) const;

        // Get all effect enabled states as a map
        std::map<std::string, bool> getEffectEnabledStates() const;

        // Update a parameter value (UI -> registry)
        void setParameterValue(const std::string& effectName, const std::string& paramName, float value);
        void setParameterValue(const std::string& effectName, const std::string& paramName, int value);
        void setParameterValue(const std::string& effectName, const std::string& paramName, bool value);

        // Get parameter by name
        EffectParam* getParameter(const std::string& effectName, const std::string& paramName);
        const EffectParam* getParameter(const std::string& effectName, const std::string& paramName) const;

        // Get the value of a scalar parameter, e.g. getParameterValue<FloatParam>("cas", "casSharpness")
        template<typename Param>
        auto getParameterValue(const std::string& effectName, const std::string& paramName) const
        {
            const auto* param = dynamic_cast<const Param*>(getParameter(effectName, paramName));
            if (!param)
                throw std::runtime_error(effectName + " has no parameter " + paramName);
            return param->value;
        }

        // Get all parameters for a specific effect (returns pointers, not clones)
        std::vector<EffectParam*> getParametersForEffect(const std::string& effectName);

        // Get config reference for effects to read values
        Config* getConfig() const { return pConfig; }

        // Check if an effect is a built-in effect
        static bool isBuiltInEffect(const std::string& name);

        // Add an effect if not already present (for dynamically added effects)
        void ensureEffect(const std::string& name, const std::string& effectPath = "");

        // Add an effect with the values from the config, in place of one with the same name
        void createEffectFromConfig(const std::string& name);

        // Go back to the effects, values and options of an earlier moment
        void restore(const EffectsSnapshot& snapshot);

        // Check if effect exists in registry
        bool hasEffect(const std::string& name) const;

        // Get the file path for an effect (for ReShade effects)
        std::string getEffectFilePath(const std::string& name) const;

        // Get the effect type for an effect (base type name, e.g., "cas" for "cas.2")
        std::string getEffectType(const std::string& name) const;

        // Check if an effect is a built-in effect (by instance name)
        bool isEffectBuiltIn(const std::string& name) const;

        // Check if an effect failed to compile
        bool hasEffectFailed(const std::string& name) const;

        // Get compilation error for an effect (empty if no error)
        std::string getEffectError(const std::string& name) const;

        // Set compilation error for an effect (marks it as failed)
        void setEffectError(const std::string& name, const std::string& error);

        // Check if the shader file of an effect couldn't be found
        bool isEffectMissing(const std::string& name) const;

        // The name of the shader file that a missing effect needs, e.g. "Clarity.fx"
        std::string getMissingFileName(const std::string& name) const;

        // Check if an effect can use the game's depth
        bool readsEffectDepth(const std::string& name) const;

        // False if the user turned off all techniques of an effect that draw to the screen
        bool drawsToScreen(const std::string& name) const;

        // Clear the errors, so that the next reload tries to create the failed effects again
        void retryFailedEffects();

        // Get preprocessor definitions for an effect (ReShade only)
        std::vector<PreprocessorDefinition>& getPreprocessorDefs(const std::string& effectName);
        const std::vector<PreprocessorDefinition>& getPreprocessorDefs(const std::string& effectName) const;

        // Set a preprocessor definition value
        void setPreprocessorDefValue(const std::string& effectName, const std::string& macroName, const std::string& value);
        void resetPreprocessorDefs(const std::string& effectName);

        // Keep the effects off the game's HUD
        bool isHudMasked() const { return maskHud; }
        void setHudMasked(bool masked) { maskHud = masked; }

        // With a masked HUD, show the effects behind its see-through parts
        bool showsEffectsBehindHud() const { return effectsBehindHud; }
        void setEffectsBehindHud(bool visible) { effectsBehindHud = visible; }

        // With a masked HUD, take into account that the game can change the colors of the whole image after the HUD
        bool adjustsToColorCorrection() const { return adjustToColorCorrection; }
        void setAdjustToColorCorrection(bool adjust) { adjustToColorCorrection = adjust; }

        // Selected effects management (ordered list for UI)
        const std::vector<std::string>& getSelectedEffects() const { return selectedEffects; }
        // The selected effects that are enabled, didn't fail and draw something. Only these are created for rendering.
        std::vector<std::string> getActiveEffects() const;

        void setSelectedEffects(const std::vector<std::string>& effects);
        void clearSelectedEffects();

        // Check if effects have been initialized from config (first load complete)
        bool isInitializedFromConfig() const { return initializedFromConfig; }

        // Initialize selected effects from config (call once at startup)
        void initializeSelectedEffectsFromConfig();

    private:
        std::vector<EffectConfig> effects;
        std::vector<std::string> selectedEffects;  // Ordered list of selected effects for UI
        bool maskHud = false;
        bool effectsBehindHud = true;
        bool adjustToColorCorrection = true;
        bool initializedFromConfig = false;        // True once first load from config is complete
        Config* pConfig = nullptr;
        mutable std::mutex mutex;

        void loadEffectFromConfig(const std::string& name);

        // Initialize built-in effect configs
        void initBuiltInEffect(const std::string& instanceName, const std::string& effectType);

        // Initialize ReShade effect config
        void initReshadeEffect(const std::string& name, const std::string& path);

        // Read parameters and preprocessor definitions from the shader file, sets compileError if that fails
        void loadReshadeEffect(EffectConfig& config);

        // Read the preprocessor definitions from the shader file, with the values from the config
        std::vector<PreprocessorDefinition> loadPreprocessorDefs(const EffectConfig& config) const;

        // Internal helpers (assume mutex is held)
        EffectConfig* findEffect(const std::string& effectName);
        const EffectConfig* findEffect(const std::string& effectName) const;
        EffectParam* findParam(EffectConfig& effect, const std::string& paramName);
        const EffectParam* findParam(const EffectConfig& effect, const std::string& paramName) const;
    };

} // namespace vkBasalt

#endif // EFFECT_REGISTRY_HPP_INCLUDED
