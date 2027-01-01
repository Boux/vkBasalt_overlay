#include "effect_history.hpp"

#include <algorithm>
#include <utility>

#include "effects/effect_registry.hpp"

namespace vkBasalt
{
    namespace
    {
        constexpr size_t MAX_STEPS = 200;

        using SharedEffect = std::shared_ptr<const EffectConfig>;

        bool hasSameValues(const EffectConfig& a, const EffectConfig& b)
        {
            const auto isSameParam      = [](const auto& p, const auto& q) { return p->name == q->name && p->serialize() == q->serialize(); };
            const auto isSameDefinition = [](const auto& p, const auto& q) { return p.name == q.name && p.value == q.value; };
            return a.enabled == b.enabled && a.type == b.type && a.effectType == b.effectType && a.filePath == b.filePath
                   && std::ranges::equal(a.parameters, b.parameters, isSameParam)
                   && std::ranges::equal(a.preprocessorDefs, b.preprocessorDefs, isSameDefinition);
        }

        // An effect gets its parameters when its shader was downloaded or repaired, the user didn't change them
        bool wasLoaded(const EffectConfig& before, const EffectConfig& now)
        {
            return before.hasFailed() && before.parameters.empty() && !now.hasFailed() && before.enabled == now.enabled;
        }

        bool isSameEffect(const SharedEffect& before, const SharedEffect& now)
        {
            return before == now || hasSameValues(*before, *now) || wasLoaded(*before, *now);
        }

        bool isSameForUser(const EffectsSnapshot& before, const EffectsSnapshot& now)
        {
            return before.configName == now.configName && before.config->getConfigFilePath() == now.config->getConfigFilePath()
                   && before.selectedEffects == now.selectedEffects && before.maskHud == now.maskHud
                   && before.effectsBehindHud == now.effectsBehindHud && before.adjustToColorCorrection == now.adjustToColorCorrection
                   && std::ranges::equal(before.effects, now.effects, isSameEffect);
        }

        SharedEffect shareEffect(const EffectConfig& effect, const std::vector<SharedEffect>& lastEffects)
        {
            const auto last = std::ranges::find(lastEffects, effect.name, [](const SharedEffect& other) { return other->name; });
            if (last != lastEffects.end() && (*last)->compileError == effect.compileError && hasSameValues(**last, effect))
                return *last;
            return std::make_shared<const EffectConfig>(effect.clone());
        }

        std::vector<SharedEffect> shareEffects(const EffectRegistry& registry, const std::vector<SharedEffect>& lastEffects)
        {
            std::vector<SharedEffect> result;
            for (const auto& name : registry.getSelectedEffects())
            {
                const auto& effects = registry.getAllEffects();
                const auto  effect  = std::ranges::find(effects, name, &EffectConfig::name);
                if (effect != effects.end() && std::ranges::none_of(result, [&](const SharedEffect& other) { return other->name == name; }))
                    result.push_back(shareEffect(*effect, lastEffects));
            }
            return result;
        }
    } // anonymous namespace

    bool EffectHistory::update(const EffectRegistry& registry, const std::shared_ptr<Config>& config, const std::string& configName)
    {
        EffectsSnapshot now = {
            .configName              = configName,
            .config                  = config,
            .configLines             = config->getLines(),
            .selectedEffects         = registry.getSelectedEffects(),
            .effects                 = shareEffects(registry, current ? current->effects : std::vector<SharedEffect>()),
            .maskHud                 = registry.isHudMasked(),
            .effectsBehindHud        = registry.showsEffectsBehindHud(),
            .adjustToColorCorrection = registry.adjustsToColorCorrection(),
        };

        const bool isNewStep = current && !isSameForUser(*current, now);
        if (isNewStep)
        {
            undoSteps.push_back(std::move(*current));
            redoSteps.clear();
        }
        if (undoSteps.size() > MAX_STEPS)
            undoSteps.pop_front();
        current = std::move(now);
        return isNewStep;
    }

    void EffectHistory::followRename(const RenamedConfig& renamed)
    {
        const auto rename = [&](EffectsSnapshot& step) {
            step.config->followRename(renamed.oldPath, renamed.newPath);
            if (step.configName == renamed.oldName)
                step.configName = renamed.newName;
        };
        if (current)
            rename(*current);
        std::ranges::for_each(undoSteps, rename);
        std::ranges::for_each(redoSteps, rename);
    }

    void EffectHistory::joinLastStep()
    {
        if (undoSteps.empty())
            return;

        current = std::move(undoSteps.back());
        undoSteps.pop_back();
    }

    std::optional<EffectsSnapshot> EffectHistory::move(std::deque<EffectsSnapshot>& from, std::deque<EffectsSnapshot>& to)
    {
        if (from.empty())
            return std::nullopt;

        to.push_back(std::move(*current));
        current = std::move(from.back());
        from.pop_back();
        return current;
    }
} // namespace vkBasalt
