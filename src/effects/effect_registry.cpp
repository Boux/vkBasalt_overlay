#include "effect_registry.hpp"

#include <algorithm>
#include <filesystem>
#include <iterator>
#include <set>

#include "reshade_parser.hpp"
#include "shader_folders.hpp"
#include "builtin/builtin_effects.hpp"
#include "logger.hpp"

namespace vkBasalt
{

    namespace
    {
        // "cas.casSharpness" sets it for one effect, "casSharpness" for every effect of that type
        template<typename T>
        T getBuiltInOption(Config* pConfig, const std::string& effectName, const std::string& name, const T& defaultValue)
        {
            return pConfig->getInstanceOption<T>(effectName, name, pConfig->getOption<T>(name, defaultValue));
        }

        // Helper to create a float parameter
        std::unique_ptr<FloatParam> makeFloatParam(
            const std::string& effectName,
            const std::string& name,
            const std::string& label,
            float defaultVal,
            float minVal,
            float maxVal,
            Config* pConfig)
        {
            auto p = std::make_unique<FloatParam>();
            p->effectName = effectName;
            p->name = name;
            p->label = label;
            p->defaultValue = defaultVal;
            p->value = getBuiltInOption<float>(pConfig, effectName, name, defaultVal);
            p->minValue = minVal;
            p->maxValue = maxVal;
            return p;
        }

        // Helper to create an int parameter
        std::unique_ptr<IntParam> makeIntParam(
            const std::string& effectName,
            const std::string& name,
            const std::string& label,
            int defaultVal,
            int minVal,
            int maxVal,
            Config* pConfig)
        {
            auto p = std::make_unique<IntParam>();
            p->effectName = effectName;
            p->name = name;
            p->label = label;
            p->defaultValue = defaultVal;
            p->value = getBuiltInOption<int32_t>(pConfig, effectName, name, defaultVal);
            p->minValue = minVal;
            p->maxValue = maxVal;
            return p;
        }

        // Helper to create a string parameter
        std::unique_ptr<StringParam> makeStringParam(const std::string& effectName, const ParamDef& def, Config* pConfig)
        {
            auto p = std::make_unique<StringParam>();
            p->effectName = effectName;
            p->name = def.name;
            p->label = def.label;
            p->defaultValue = def.defaultString;
            p->value = getBuiltInOption<std::string>(pConfig, effectName, def.name, def.defaultString);
            p->items = def.items;
            p->fileTypes = def.fileTypes;
            return p;
        }

        // The first one that draws to the screen, and the ones before it because it can need them
        std::vector<std::string> getDefaultTechniques(const std::vector<Technique>& techniques)
        {
            std::vector<std::string> names;
            for (const auto& technique : techniques)
            {
                names.push_back(technique.name);
                if (technique.drawsToScreen)
                    break;
            }
            return names;
        }

        std::unique_ptr<TechniquesParam> makeTechniquesParam(const std::string& effectName, const std::vector<Technique>& techniques, Config* pConfig)
        {
            auto p = std::make_unique<TechniquesParam>();
            p->effectName = effectName;
            p->name = TechniquesParam::NAME;
            p->label = "Techniques";
            p->techniques = techniques;
            p->defaultValue = getDefaultTechniques(techniques);

            const auto names = pConfig->getInstanceOption<std::vector<std::string>>(effectName, p->name, p->defaultValue);
            const auto isKnown = [&](const std::string& name) {
                return std::any_of(techniques.begin(), techniques.end(), [&](const Technique& technique) { return technique.name == name; });
            };
            std::copy_if(names.begin(), names.end(), std::back_inserter(p->value), isKnown);

            // Another version of the shader can have other techniques
            if (p->value.empty() && names != std::vector<std::string>{TechniquesParam::NONE})
                p->value = p->defaultValue;

            // Presets don't have these, because ReShade runs them anyway
            for (const auto& technique : techniques)
                if (technique.runsAlways && !p->value.empty() && !p->isRunning(technique.name))
                    p->setRunning(technique.name, true);
            return p;
        }

        // The config can have a path for the effect, otherwise the effect is named like the file
        std::string getShaderFileName(const std::string& name, Config* pConfig)
        {
            const std::filesystem::path path = pConfig->getOption<std::string>(name, "");
            return path.empty() ? name + ".fx" : path.filename().string();
        }

        // Try to find effect file path
        std::string findEffectPath(const std::string& name, Config* pConfig)
        {
            // Callers that already know the file pass its full path
            if (std::filesystem::path(name).is_absolute() && std::filesystem::exists(name))
                return name;

            // First check if path is directly configured
            std::string path = pConfig->getOption<std::string>(name, "");
            if (!path.empty() && std::filesystem::exists(path))
                return path;

            path = findShaderFile(getShaderFileName(name, pConfig));
            return path.empty() ? findShaderFile(name) : path;
        }
    } // anonymous namespace

    bool EffectRegistry::isBuiltInEffect(const std::string& name)
    {
        return BuiltInEffects::instance().isBuiltIn(name);
    }

    void EffectRegistry::initialize(Config* pConfig)
    {
        std::lock_guard<std::mutex> lock(mutex);
        this->pConfig = pConfig;
        maskHud = pConfig->getOption<bool>("maskHud", false);
        effectsBehindHud = pConfig->getOption<bool>("effectsBehindHud", true);
        adjustToColorCorrection = pConfig->getOption<bool>("adjustToColorCorrection", true);
        effects.clear();

        std::vector<std::string> effectNames = pConfig->getOption<std::vector<std::string>>("effects");
        std::vector<std::string> disabledEffects = pConfig->getOption<std::vector<std::string>>("disabledEffects");

        // Build set for quick lookup
        std::set<std::string> disabledSet(disabledEffects.begin(), disabledEffects.end());

        for (const auto& name : effectNames)
        {
            loadEffectFromConfig(name);

            // Set enabled state based on disabledEffects list
            if (!effects.empty() && disabledSet.count(name))
                effects.back().enabled = false;
        }

        Logger::debug("EffectRegistry: initialized " + std::to_string(effects.size()) + " effects");
    }

    void EffectRegistry::loadEffectFromConfig(const std::string& name)
    {
        // Check if there's a stored effect type/path for this effect
        // Format: "cas.2 = cas" (built-in) or "Clarity = /path/to/Clarity.fx" (ReShade)
        std::string storedValue = pConfig->getOption<std::string>(name, "");

        if (!storedValue.empty() && isBuiltInEffect(storedValue))
        {
            // Stored value is a built-in type name (e.g., "cas.2 = cas")
            initBuiltInEffect(name, storedValue);
        }
        else if (isBuiltInEffect(name))
        {
            // Effect name itself is a built-in (e.g., "cas")
            initBuiltInEffect(name, name);
        }
        else
        {
            // Try to find as ReShade effect
            initReshadeEffect(name, findEffectPath(name, pConfig));
        }
    }

    void EffectRegistry::createEffectFromConfig(const std::string& name)
    {
        std::lock_guard<std::mutex> lock(mutex);
        std::erase_if(effects, [&name](const EffectConfig& effect) { return effect.name == name; });
        loadEffectFromConfig(name);
    }

    void EffectRegistry::restore(const EffectsSnapshot& snapshot)
    {
        {
            std::lock_guard<std::mutex> lock(mutex);
            pConfig                 = snapshot.config.get();
            selectedEffects         = snapshot.selectedEffects;
            maskHud                 = snapshot.maskHud;
            effectsBehindHud        = snapshot.effectsBehindHud;
            adjustToColorCorrection = snapshot.adjustToColorCorrection;

            effects.clear();
            for (const auto& effect : snapshot.effects)
                effects.push_back(effect->clone());
        }
        retryFailedEffects(); // Their shaders can be there now
    }

    void EffectRegistry::initBuiltInEffect(const std::string& instanceName, const std::string& effectType)
    {
        const auto* def = BuiltInEffects::instance().getDef(effectType);
        if (!def)
        {
            Logger::err("Unknown built-in effect type: " + effectType);
            return;
        }

        EffectConfig config;
        config.name = instanceName;
        config.effectType = effectType;
        config.type = EffectType::BuiltIn;
        config.enabled = true;

        // Create parameters from centralized definitions
        for (const auto& paramDef : def->params)
        {
            if (paramDef.type == ParamType::Float)
            {
                config.parameters.push_back(
                    makeFloatParam(instanceName, paramDef.name, paramDef.label,
                                   paramDef.defaultFloat, paramDef.minFloat, paramDef.maxFloat, pConfig));
            }
            else if (paramDef.type == ParamType::Int)
            {
                config.parameters.push_back(
                    makeIntParam(instanceName, paramDef.name, paramDef.label,
                                 paramDef.defaultInt, paramDef.minInt, paramDef.maxInt, pConfig));
            }
            else if (paramDef.type == ParamType::String)
            {
                config.parameters.push_back(makeStringParam(instanceName, paramDef, pConfig));
            }
        }

        effects.push_back(std::move(config));
    }

    void EffectRegistry::initReshadeEffect(const std::string& name, const std::string& path)
    {
        EffectConfig config;
        config.name = name;
        config.filePath = path;
        config.type = EffectType::ReShade;
        config.enabled = true;

        loadReshadeEffect(config);
        effects.push_back(std::move(config));
    }

    void EffectRegistry::loadReshadeEffect(EffectConfig& config)
    {
        const std::string& name = config.name;
        const std::string& path = config.filePath;

        if (path.empty())
        {
            config.compileError = "couldn't find the shader file";
            Logger::err("EffectRegistry: could not find effect file for: " + name);
            return;
        }

        // Extract effectType from filename (e.g., "/path/to/Clarity.fx" -> "Clarity")
        config.effectType = std::filesystem::path(path).stem().string();

        // A wrong value can be the reason why the shader failed, so keep the ones that were changed since then
        if (config.preprocessorDefs.empty())
            config.preprocessorDefs = loadPreprocessorDefs(config);

        // Test shader compilation first to catch errors
        ShaderTestResult testResult = testShaderCompilation(name, path, config.preprocessorDefs);
        if (!testResult.success)
        {
            config.compileError = testResult.errorMessage;
            Logger::err("EffectRegistry: failed to compile " + name + ": " + testResult.errorMessage);
            return;
        }

        // Only parse parameters if compilation succeeded
        config.parameters = parseReshadeEffect(name, path, pConfig, config.preprocessorDefs);
        config.readsDepth = !testResult.techniques.empty() && testResult.techniques[0].readsDepth;
        if (testResult.techniques.size() > 1)
            config.parameters.insert(config.parameters.begin(), makeTechniquesParam(name, testResult.techniques, pConfig));

        Logger::debug("EffectRegistry: loaded ReShade effect " + name + " with " +
                      std::to_string(config.parameters.size()) + " parameters and " +
                      std::to_string(config.preprocessorDefs.size()) + " preprocessor defs");
    }

    std::vector<PreprocessorDefinition> EffectRegistry::loadPreprocessorDefs(const EffectConfig& config) const
    {
        std::vector<PreprocessorDefinition> defs = extractPreprocessorDefinitions(config.name, config.filePath);

        // Override default values with any saved values from config
        // Config format: effectName@MACRO = value
        for (auto& def : defs)
        {
            std::string configKey = config.name + "@" + def.name;
            std::string savedValue = pConfig->getOption<std::string>(configKey, "");
            if (savedValue.empty())
                continue;

            def.value = savedValue;
            Logger::debug("EffectRegistry: loaded preprocessor def " + configKey + " = " + savedValue);
        }
        return defs;
    }

    std::vector<const EffectConfig*> EffectRegistry::getEnabledEffects() const
    {
        std::lock_guard<std::mutex> lock(mutex);
        std::vector<const EffectConfig*> enabled;

        for (const auto& effect : effects)
        {
            if (effect.enabled)
                enabled.push_back(&effect);
        }

        return enabled;
    }

    std::vector<std::unique_ptr<EffectParam>> EffectRegistry::getAllParameters() const
    {
        std::lock_guard<std::mutex> lock(mutex);
        std::vector<std::unique_ptr<EffectParam>> params;

        for (const auto& effect : effects)
        {
            for (const auto& p : effect.parameters)
                params.push_back(p->clone());
        }

        return params;
    }

    // Internal helper to find effect by name (assumes mutex is held)
    EffectConfig* EffectRegistry::findEffect(const std::string& effectName)
    {
        for (auto& effect : effects)
        {
            if (effect.name == effectName)
                return &effect;
        }
        return nullptr;
    }

    const EffectConfig* EffectRegistry::findEffect(const std::string& effectName) const
    {
        for (const auto& effect : effects)
        {
            if (effect.name == effectName)
                return &effect;
        }
        return nullptr;
    }

    // Internal helper to find parameter within an effect (assumes mutex is held)
    EffectParam* EffectRegistry::findParam(EffectConfig& effect, const std::string& paramName)
    {
        for (auto& param : effect.parameters)
        {
            if (param->name == paramName)
                return param.get();
        }
        return nullptr;
    }

    const EffectParam* EffectRegistry::findParam(const EffectConfig& effect, const std::string& paramName) const
    {
        for (const auto& param : effect.parameters)
        {
            if (param->name == paramName)
                return param.get();
        }
        return nullptr;
    }

    void EffectRegistry::setEffectEnabled(const std::string& effectName, bool enabled)
    {
        std::lock_guard<std::mutex> lock(mutex);

        EffectConfig* effect = findEffect(effectName);
        if (effect)
            effect->enabled = enabled;
    }

    bool EffectRegistry::isEffectEnabled(const std::string& effectName) const
    {
        std::lock_guard<std::mutex> lock(mutex);

        const EffectConfig* effect = findEffect(effectName);
        return effect ? effect->enabled : false;
    }

    std::vector<std::string> EffectRegistry::getActiveEffects() const
    {
        const auto isActive = [this](const std::string& name) { return isEffectEnabled(name) && !hasEffectFailed(name) && drawsToScreen(name); };

        std::vector<std::string> activeEffects;
        std::copy_if(selectedEffects.begin(), selectedEffects.end(), std::back_inserter(activeEffects), isActive);
        return activeEffects;
    }

    std::map<std::string, bool> EffectRegistry::getEffectEnabledStates() const
    {
        std::lock_guard<std::mutex> lock(mutex);

        std::map<std::string, bool> states;
        for (const auto& effect : effects)
            states[effect.name] = effect.enabled;
        return states;
    }

    void EffectRegistry::setParameterValue(const std::string& effectName, const std::string& paramName, float value)
    {
        std::lock_guard<std::mutex> lock(mutex);

        EffectConfig* effect = findEffect(effectName);
        if (!effect)
            return;

        EffectParam* param = findParam(*effect, paramName);
        if (param && param->getType() == ParamType::Float)
            static_cast<FloatParam*>(param)->value = value;
    }

    void EffectRegistry::setParameterValue(const std::string& effectName, const std::string& paramName, int value)
    {
        std::lock_guard<std::mutex> lock(mutex);

        EffectConfig* effect = findEffect(effectName);
        if (!effect)
            return;

        EffectParam* param = findParam(*effect, paramName);
        if (param && param->getType() == ParamType::Int)
            static_cast<IntParam*>(param)->value = value;
    }

    void EffectRegistry::setParameterValue(const std::string& effectName, const std::string& paramName, bool value)
    {
        std::lock_guard<std::mutex> lock(mutex);

        EffectConfig* effect = findEffect(effectName);
        if (!effect)
            return;

        EffectParam* param = findParam(*effect, paramName);
        if (param && param->getType() == ParamType::Bool)
            static_cast<BoolParam*>(param)->value = value;
    }

    EffectParam* EffectRegistry::getParameter(const std::string& effectName, const std::string& paramName)
    {
        std::lock_guard<std::mutex> lock(mutex);

        EffectConfig* effect = findEffect(effectName);
        if (!effect)
            return nullptr;

        return findParam(*effect, paramName);
    }

    const EffectParam* EffectRegistry::getParameter(const std::string& effectName, const std::string& paramName) const
    {
        std::lock_guard<std::mutex> lock(mutex);

        const EffectConfig* effect = findEffect(effectName);
        if (!effect)
            return nullptr;

        return findParam(*effect, paramName);
    }

    std::vector<EffectParam*> EffectRegistry::getParametersForEffect(const std::string& effectName)
    {
        std::lock_guard<std::mutex> lock(mutex);
        std::vector<EffectParam*> result;

        EffectConfig* effect = findEffect(effectName);
        if (!effect)
            return result;

        for (auto& param : effect->parameters)
            result.push_back(param.get());

        return result;
    }

    bool EffectRegistry::hasEffect(const std::string& name) const
    {
        std::lock_guard<std::mutex> lock(mutex);
        return findEffect(name) != nullptr;
    }

    std::string EffectRegistry::getEffectFilePath(const std::string& name) const
    {
        std::lock_guard<std::mutex> lock(mutex);
        const EffectConfig* effect = findEffect(name);
        return effect ? effect->filePath : "";
    }

    std::string EffectRegistry::getEffectType(const std::string& name) const
    {
        std::lock_guard<std::mutex> lock(mutex);
        const EffectConfig* effect = findEffect(name);
        return effect ? effect->effectType : "";
    }

    bool EffectRegistry::isEffectBuiltIn(const std::string& name) const
    {
        std::lock_guard<std::mutex> lock(mutex);
        const EffectConfig* effect = findEffect(name);
        return effect ? (effect->type == EffectType::BuiltIn) : false;
    }

    bool EffectRegistry::hasEffectFailed(const std::string& name) const
    {
        std::lock_guard<std::mutex> lock(mutex);
        const EffectConfig* effect = findEffect(name);
        return effect ? effect->hasFailed() : false;
    }

    std::string EffectRegistry::getEffectError(const std::string& name) const
    {
        std::lock_guard<std::mutex> lock(mutex);
        const EffectConfig* effect = findEffect(name);
        return effect ? effect->compileError : "";
    }

    bool EffectRegistry::isEffectMissing(const std::string& name) const
    {
        std::lock_guard<std::mutex> lock(mutex);
        const EffectConfig* effect = findEffect(name);
        return effect && effect->isMissing();
    }

    std::string EffectRegistry::getMissingFileName(const std::string& name) const
    {
        std::lock_guard<std::mutex> lock(mutex);
        return getShaderFileName(name, pConfig);
    }

    bool EffectRegistry::readsEffectDepth(const std::string& name) const
    {
        std::lock_guard<std::mutex> lock(mutex);
        const EffectConfig* effect = findEffect(name);
        if (!effect)
            return false;

        const auto* techniques = dynamic_cast<const TechniquesParam*>(findParam(*effect, TechniquesParam::NAME));
        return techniques ? techniques->readsDepth() : effect->readsDepth;
    }

    bool EffectRegistry::drawsToScreen(const std::string& name) const
    {
        const auto* techniques = dynamic_cast<const TechniquesParam*>(getParameter(name, TechniquesParam::NAME));
        return !techniques || techniques->drawsToScreen();
    }

    void EffectRegistry::setEffectError(const std::string& name, const std::string& error)
    {
        std::lock_guard<std::mutex> lock(mutex);
        EffectConfig* effect = findEffect(name);
        if (effect)
            effect->compileError = error;
    }

    void EffectRegistry::retryFailedEffects()
    {
        std::lock_guard<std::mutex> lock(mutex);
        for (auto& effect : effects)
        {
            if (!effect.hasFailed())
                continue;

            effect.compileError.clear();

            // Keep the current values if the shader was loaded before and only failed later
            if (effect.type != EffectType::ReShade || !effect.parameters.empty())
                continue;

            if (effect.filePath.empty())
                effect.filePath = findEffectPath(effect.name, pConfig);
            loadReshadeEffect(effect);
        }
    }

    void EffectRegistry::ensureEffect(const std::string& instanceName, const std::string& effectType)
    {
        {
            std::lock_guard<std::mutex> lock(mutex);
            if (findEffect(instanceName))
                return;
        }

        // If effectType not provided, assume instanceName is the effect type
        std::string type = effectType.empty() ? instanceName : effectType;

        if (isBuiltInEffect(type))
        {
            initBuiltInEffect(instanceName, type);
            return;
        }

        // Use effectType to find the shader file
        initReshadeEffect(instanceName, findEffectPath(type, pConfig));
    }

    // Static empty vector for returning when effect not found
    static std::vector<PreprocessorDefinition> emptyDefs;

    std::vector<PreprocessorDefinition>& EffectRegistry::getPreprocessorDefs(const std::string& effectName)
    {
        std::lock_guard<std::mutex> lock(mutex);
        EffectConfig* effect = findEffect(effectName);
        return effect ? effect->preprocessorDefs : emptyDefs;
    }

    const std::vector<PreprocessorDefinition>& EffectRegistry::getPreprocessorDefs(const std::string& effectName) const
    {
        std::lock_guard<std::mutex> lock(mutex);
        const EffectConfig* effect = findEffect(effectName);
        return effect ? effect->preprocessorDefs : emptyDefs;
    }

    void EffectRegistry::setPreprocessorDefValue(const std::string& effectName, const std::string& macroName, const std::string& value)
    {
        std::lock_guard<std::mutex> lock(mutex);
        EffectConfig* effect = findEffect(effectName);
        if (!effect)
            return;

        for (auto& def : effect->preprocessorDefs)
        {
            if (def.name == macroName)
            {
                def.value = value;
                return;
            }
        }
    }

    void EffectRegistry::resetPreprocessorDefs(const std::string& effectName)
    {
        std::lock_guard<std::mutex> lock(mutex);
        EffectConfig* effect = findEffect(effectName);
        if (!effect)
            return;

        for (auto& def : effect->preprocessorDefs)
            def.value = def.defaultValue;
    }

    void EffectRegistry::setSelectedEffects(const std::vector<std::string>& effects)
    {
        std::lock_guard<std::mutex> lock(mutex);
        selectedEffects = effects;
    }

    void EffectRegistry::clearSelectedEffects()
    {
        std::lock_guard<std::mutex> lock(mutex);
        selectedEffects.clear();
    }

    void EffectRegistry::initializeSelectedEffectsFromConfig()
    {
        if (initializedFromConfig || !pConfig)
            return;

        // Read effects list from config
        std::vector<std::string> configEffects = pConfig->getOption<std::vector<std::string>>("effects", {});
        std::vector<std::string> disabledEffects = pConfig->getOption<std::vector<std::string>>("disabledEffects", {});

        // Build set of disabled effects for quick lookup
        std::set<std::string> disabledSet(disabledEffects.begin(), disabledEffects.end());

        // Set selected effects
        {
            std::lock_guard<std::mutex> lock(mutex);
            selectedEffects = configEffects;
        }

        // Ensure effects exist in registry before setting enabled states
        for (const auto& effectName : configEffects)
            ensureEffect(effectName);

        // Set enabled states (disabled if in disabledEffects list)
        for (const auto& effectName : configEffects)
        {
            bool enabled = (disabledSet.find(effectName) == disabledSet.end());
            setEffectEnabled(effectName, enabled);
        }

        initializedFromConfig = true;
        Logger::debug("EffectRegistry: initialized " + std::to_string(configEffects.size()) +
                      " effects from config (" + std::to_string(disabledEffects.size()) + " disabled)");
    }

} // namespace vkBasalt
