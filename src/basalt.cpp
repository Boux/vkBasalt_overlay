#include "vulkan_include.hpp"

#include <mutex>
#include <map>
#include <set>
#include <chrono>
#include <vector>
#include <unordered_map>
#include <iostream>
#include <string>
#include <memory>
#include <cstring>
#include <filesystem>
#include <algorithm>

#include "util.hpp"
#include "keyboard_input.hpp"
#include "input_blocker.hpp"
#include "game_window.hpp"
#include "wayland_connection.hpp"
#include "wayland_surface_size.hpp"

#include "logical_device.hpp"
#include "logical_swapchain.hpp"

#include "image_view.hpp"
#include "sampler.hpp"
#include "framebuffer.hpp"
#include "descriptor_set.hpp"
#include "shader.hpp"
#include "graphics_pipeline.hpp"
#include "command_buffer.hpp"
#include "buffer.hpp"
#include "queue.hpp"
#include "config.hpp"
#include "config_serializer.hpp"
#include "settings_manager.hpp"
#include "fake_swapchain.hpp"
#include "renderpass.hpp"
#include "running_game.hpp"
#include "format.hpp"
#include "logger.hpp"

#include "depth_finder/depth_finder.hpp"
#include "effects/effect.hpp"
#include "effects/effect_reshade.hpp"
#include "effects/effect_transfer.hpp"
#include "effects/builtin/builtin_effects.hpp"
#include "imgui_overlay.hpp"
#include "effects/effect_registry.hpp"
#include "frame_recorder/frame_recorder.hpp"
#include "frame_recorder/hooks.hpp"
#include "gamepad/gamepad_input.hpp"
#include "hud_finder/command_buffers.hpp"
#include "hud_finder/hud_finder.hpp"
#include "layer_loading.hpp"
#include "thread_exit.hpp"

#if defined(__GNUC__) && __GNUC__ >= 4
#define VK_BASALT_EXPORT __attribute__((visibility("default")))
#else
#error "Unsupported platform!"
#endif

namespace vkBasalt
{
    // Objects that our functions use are never destroyed: the game's threads can still call Vulkan while it exits
    auto& pBaseConfig    = *new std::shared_ptr<Config>();  // Always vkBasalt.conf
    auto& pConfig        = *new std::shared_ptr<Config>();  // Current config (base + overlay)
    auto& effectRegistry = *new EffectRegistry();           // Single source of truth for effect configs

    Logger& Logger::s_instance = *new Logger();

    // layer book-keeping information, to store dispatch tables by key
    auto& instanceDispatchMap = *new std::unordered_map<void*, InstanceDispatch>();
    auto& instanceMap         = *new std::unordered_map<void*, VkInstance>();
    auto& instanceVersionMap  = *new std::unordered_map<void*, uint32_t>();

    // Never destroyed: games can exit without vkDestroyDevice, and then it's too late to call Vulkan from destructors
    auto& deviceMap    = *new std::unordered_map<void*, std::shared_ptr<LogicalDevice>>();
    auto& swapchainMap = *new std::unordered_map<VkSwapchainKHR, std::shared_ptr<LogicalSwapchain>>();

    // Never destroyed either: the game's Wayland connection can already be closed when it exits
    auto& surfaceWindowMap = *new std::unordered_map<VkSurfaceKHR, GameWindow>();

    // Lock order: effectLock, then LogicalDevice::queueLock, then globalLock

    // Protects the maps above. Never call the next layer while holding it: a layer like lsfg-vk creates its own
    // instance and device from inside our calls, which comes back to vkBasalt on the same thread.
    std::mutex globalLock;

    // Protects the config, the effect registry, the overlay, depth images and the contents of LogicalSwapchain.
    // Don't hold it while calling the next layer to create, destroy or present, for the same reason.
    std::mutex effectLock;
#ifdef _GCC_
    using scoped_lock __attribute__((unused)) = std::lock_guard<std::mutex>;
#else
    using scoped_lock = std::lock_guard<std::mutex>;
#endif

    template<typename DispatchableType>
    void* GetKey(DispatchableType inst)
    {
        return *(void**) inst;
    }

    LogicalDevice* findDeviceByKey(void* key)
    {
        scoped_lock l(globalLock);
        auto it = deviceMap.find(key);
        return it == deviceMap.end() ? nullptr : it->second.get();
    }

    LogicalSwapchain* findSwapchain(VkSwapchainKHR swapchain)
    {
        scoped_lock l(globalLock);
        auto it = swapchainMap.find(swapchain);
        return it == swapchainMap.end() ? nullptr : it->second.get();
    }

    // The pointers stay valid while effectLock is held
    std::vector<LogicalSwapchain*> getSwapchains()
    {
        scoped_lock l(globalLock);
        std::vector<LogicalSwapchain*> swapchains;
        for (auto& [_, pLogicalSwapchain] : swapchainMap)
            swapchains.push_back(pLogicalSwapchain.get());
        return swapchains;
    }

    // Cached available effects data (to avoid re-parsing config every frame)
    struct CachedEffectsData
    {
        std::vector<std::string> currentConfigEffects;
        std::vector<std::string> defaultConfigEffects;
        std::map<std::string, std::string> effectPaths;
        std::string configPath;
        bool initialized = false;
    };
    auto& cachedEffects = *new CachedEffectsData();

    // Cached parameters (to avoid re-parsing config every frame)
    struct CachedParametersData
    {
        std::vector<std::unique_ptr<EffectParam>> parameters;
        std::vector<std::string> effectNames;  // Effects when params were collected
        std::string configPath;
        bool dirty = true;  // Set to true to force recollection
    };
    auto& cachedParams = *new CachedParametersData();

    // Debounce for resize - delays effect reload until resize stops
    struct ResizeDebounceState
    {
        std::chrono::steady_clock::time_point lastResizeTime;
        bool pending = false;
    };
    ResizeDebounceState resizeDebounce;
    constexpr int64_t RESIZE_DEBOUNCE_MS = 200;

    // Only true in the first frame that something is pressed, and only while the game is focused
    bool isNewPress(bool isPressed, bool& wasPressed, const GameWindow& gameWindow)
    {
        const bool isNew = isPressed && !wasPressed;
        wasPressed       = isPressed;
        return isNew && isGameFocused(gameWindow);
    }

    bool handleKeyPress(uint32_t keySymbol, bool& wasPressed, const GameWindow& gameWindow)
    {
        return isNewPress(isKeyPressed(keySymbol, gameWindow), wasPressed, gameWindow);
    }

    // The GPU has to be done with the previous ones
    void createEffectCommandBuffers(LogicalDevice* pLogicalDevice, LogicalSwapchain* pLogicalSwapchain)
    {
        const uint32_t imageCount = pLogicalSwapchain->imageCount;
        const bool     masksHud   = pLogicalSwapchain->masksHud;
        pLogicalSwapchain->effectTimer.create(pLogicalDevice, imageCount, pLogicalSwapchain->effects.size());
        pLogicalSwapchain->commandBuffersEffect = allocateCommandBuffer(pLogicalDevice, imageCount * (masksHud ? MaskedInput::COUNT : 1));

        for (const std::shared_ptr<Effect>& pEffect : pLogicalSwapchain->effects)
            pEffect->useDepthImage(pLogicalSwapchain->depthInput.getView());
        for (uint32_t i = 0; i < pLogicalSwapchain->commandBuffersEffect.size(); i++)
            writeCommandBuffer(pLogicalDevice, pLogicalSwapchain->effects, masksHud ? i / imageCount : i,
                               pLogicalSwapchain->commandBuffersEffect[i], &pLogicalSwapchain->effectTimer, i % imageCount);
    }

    // Helper to reallocate and rewrite command buffers for a swapchain
    void reallocateCommandBuffers(
        LogicalDevice* pLogicalDevice,
        LogicalSwapchain* pLogicalSwapchain)
    {
        // Free existing command buffers
        if (!pLogicalSwapchain->commandBuffersEffect.empty())
        {
            pLogicalDevice->vkd.FreeCommandBuffers(
                pLogicalDevice->device, pLogicalDevice->commandPool,
                pLogicalSwapchain->commandBuffersEffect.size(),
                pLogicalSwapchain->commandBuffersEffect.data());
        }
        if (!pLogicalSwapchain->commandBuffersNoEffect.empty())
        {
            pLogicalDevice->vkd.FreeCommandBuffers(
                pLogicalDevice->device, pLogicalDevice->commandPool,
                pLogicalSwapchain->commandBuffersNoEffect.size(),
                pLogicalSwapchain->commandBuffersNoEffect.data());
        }

        createEffectCommandBuffers(pLogicalDevice, pLogicalSwapchain);

        // Allocate and write no-effect command buffers
        pLogicalSwapchain->commandBuffersNoEffect = allocateCommandBuffer(pLogicalDevice, pLogicalSwapchain->imageCount);
        writeCommandBuffers(pLogicalDevice, {pLogicalSwapchain->defaultTransfer},
                           VK_NULL_HANDLE,
                           pLogicalSwapchain->commandBuffersNoEffect);
    }

    // The effects keep reading the same image, so this only does something when the finder has a new one
    void updateDepthInput(LogicalSwapchain& swapchain, const std::shared_ptr<const DepthCopy>& pCopy)
    {
        if (swapchain.depthInput.getCopy() == pCopy)
            return;

        waitForQueue(swapchain.pLogicalDevice);
        swapchain.depthInput.setCopy(swapchain.pLogicalDevice, pCopy);
        reallocateCommandBuffers(swapchain.pLogicalDevice, &swapchain);
    }

    void stopTechniques(LogicalSwapchain& swapchain)
    {
        bool hasStopped = false;
        for (const std::shared_ptr<Effect>& pEffect : swapchain.effects)
            hasStopped |= pEffect->stopTechniques();
        if (!hasStopped)
            return;

        Logger::debug("recording the effects again without the techniques that are done");
        waitForQueue(swapchain.pLogicalDevice);
        reallocateCommandBuffers(swapchain.pLogicalDevice, &swapchain);
    }

    // Apply modified parameters from overlay to config
    void applyOverlayParams(LogicalDevice* pLogicalDevice)
    {
        // Parameters are already in EffectRegistry (the single source of truth)
        // Effects read directly from the registry when recreated
        // This function just logs for debugging
        if (!pLogicalDevice->imguiOverlay)
            return;

        Logger::info("Applying parameters from overlay - effects will read from EffectRegistry");
    }

    // Empty if only vkBasalt.conf is used
    std::string findCurrentConfig()
    {
        const char* envConfig = std::getenv("VKBASALT_CONFIG_FILE");
        if (envConfig && *envConfig)
            return envConfig;

        const std::string gameDefault = ConfigSerializer::getDefaultConfig(getRunningGame().id);
        std::error_code   error;
        if (!gameDefault.empty() && std::filesystem::exists(ConfigSerializer::getConfigPath(gameDefault), error))
            return ConfigSerializer::getConfigPath(gameDefault);

        const std::string defaultName = ConfigSerializer::getDefaultConfig();
        return defaultName.empty() ? "" : ConfigSerializer::getConfigPath(defaultName);
    }

    // Initialize configs: base (vkBasalt.conf) + current (from env/default of the game/default of all games)
    void loadConfigs()
    {
        // Ensure vkBasalt.conf exists with defaults before reading
        ConfigSerializer::ensureConfigExists();

        // Initialize settings manager (single source of truth for settings)
        settingsManager.initialize();

        // Load base config (vkBasalt.conf) - used for paths, effect definitions
        pBaseConfig = std::make_shared<Config>();

        Logger::info("game: " + getRunningGame().name + " (" + getRunningGame().id + ")");
        const std::string currentConfigPath = findCurrentConfig();

        // Load current config if specified, otherwise use base
        if (!currentConfigPath.empty())
        {
            std::ifstream file(currentConfigPath);
            if (file.good())
            {
                pConfig = std::make_shared<Config>(currentConfigPath);
                pConfig->setFallback(pBaseConfig.get());
                Logger::info("current config: " + currentConfigPath);
            }
            else
            {
                pConfig = pBaseConfig;  // Fall back to base
            }
        }
        else
        {
            pConfig = pBaseConfig;  // No current config, use base
        }

        // Initialize effect registry with current config
        effectRegistry.initialize(pConfig.get());

        if (settingsManager.needsFrameRecorder())
            FrameRecorder::enable();
        if (settingsManager.getDepthCapture())
            DepthFinder::enable();
    }

    void initConfigs()
    {
        static std::once_flag loaded;
        std::call_once(loaded, loadConfigs);
    }

    // Switch to a new config (called from overlay)
    void switchConfig(std::shared_ptr<Config> newConfig)
    {
        pConfig = std::move(newConfig);
        pConfig->setFallback(pBaseConfig.get());

        // Also clear any overrides on the base config to avoid stale values
        if (pBaseConfig)
            pBaseConfig->clearOverrides();

        // Re-initialize registry with new config
        effectRegistry.initialize(pConfig.get());
        cachedParams.dirty = true;

        Logger::info("switched to config: " + pConfig->getConfigFilePath());
    }

    // The user went back to an earlier state of the effects, which can belong to another config
    void restoreEffects(const EffectsSnapshot& snapshot)
    {
        pConfig = snapshot.config;
        pConfig->setLines(snapshot.configLines);
        pConfig->updateLastModifiedTime();
        effectRegistry.restore(snapshot);
        cachedParams.dirty = true;
    }

    // The config file was edited, its values replace the ones in the registry
    void reloadConfig()
    {
        pConfig->reload();
        effectRegistry.initialize(pConfig.get());
        effectRegistry.setSelectedEffects(pConfig->getOption<std::vector<std::string>>("effects"));
    }

    // Helper function to get available effects separated by source (uses cache)
    void getAvailableEffects(Config* pConfig,
                             std::vector<std::string>& currentConfigEffects,
                             std::vector<std::string>& defaultConfigEffects,
                             std::map<std::string, std::string>& effectPaths)
    {
        // Use cache if available and config hasn't changed
        if (cachedEffects.initialized && cachedEffects.configPath == pConfig->getConfigFilePath())
        {
            currentConfigEffects = cachedEffects.currentConfigEffects;
            defaultConfigEffects = cachedEffects.defaultConfigEffects;
            effectPaths = cachedEffects.effectPaths;
            return;
        }

        currentConfigEffects.clear();
        defaultConfigEffects.clear();
        effectPaths.clear();

        // Collect all known effect names (to avoid duplicates)
        std::set<std::string> knownEffects;

        // Get effect definitions from current config
        auto configEffects = pConfig->getEffectDefinitions();
        for (const auto& [name, path] : configEffects)
        {
            currentConfigEffects.push_back(name);
            effectPaths[name] = path;
            knownEffects.insert(name);
        }

        // Also load effect definitions from the base config file (vkBasalt.conf)
        if (pBaseConfig && pBaseConfig->getConfigFilePath() != pConfig->getConfigFilePath())
        {
            auto defaultEffects = pBaseConfig->getEffectDefinitions();
            for (const auto& [name, path] : defaultEffects)
            {
                if (knownEffects.find(name) == knownEffects.end())
                {
                    defaultConfigEffects.push_back(name);
                    effectPaths[name] = path;
                    knownEffects.insert(name);
                }
            }
        }

        // Auto-discover .fx files in all shader manager discovered paths
        ShaderManagerConfig shaderMgrConfig = ConfigSerializer::loadShaderManagerConfig();
        for (const auto& shaderPath : shaderMgrConfig.discoveredShaderPaths)
        {
            try
            {
                for (const auto& entry : std::filesystem::directory_iterator(shaderPath))
                {
                    if (!entry.is_regular_file())
                        continue;

                    std::string filename = entry.path().filename().string();
                    if (filename.size() < 4 || filename.substr(filename.size() - 3) != ".fx")
                        continue;

                    // Effect name is filename without .fx extension
                    std::string effectName = filename.substr(0, filename.size() - 3);

                    // Skip if already known (from config definitions or other paths)
                    if (knownEffects.find(effectName) != knownEffects.end())
                        continue;

                    defaultConfigEffects.push_back(effectName);
                    effectPaths[effectName] = entry.path().string();
                    knownEffects.insert(effectName);
                }
            }
            catch (const std::filesystem::filesystem_error& e)
            {
                Logger::warn("failed to scan shader path " + shaderPath + ": " + std::string(e.what()));
            }
        }

        // Sort discovered effects alphabetically
        std::sort(defaultConfigEffects.begin(), defaultConfigEffects.end());

        // Update cache
        cachedEffects.currentConfigEffects = currentConfigEffects;
        cachedEffects.defaultConfigEffects = defaultConfigEffects;
        cachedEffects.effectPaths = effectPaths;
        cachedEffects.configPath = pConfig->getConfigFilePath();
        cachedEffects.initialized = true;
    }

    // If it fails, the effect is replaced by one that only copies the image
    std::shared_ptr<Effect> createEffect(LogicalSwapchain*           pLogicalSwapchain,
                                         LogicalDevice*              pLogicalDevice,
                                         Config*                     pConfig,
                                         const std::string&          effectName,
                                         const std::vector<VkImage>& firstImages,
                                         const std::vector<VkImage>& secondImages)
    {
        // Get effect type from registry (handles instance names like "cas.2")
        std::string effectType = effectRegistry.getEffectType(effectName);
        if (effectType.empty())
            effectType = effectName;

        try
        {
            if (const auto* def = BuiltInEffects::instance().getDef(effectType))
            {
                const VkFormat format = def->usesSrgbFormat ? convertToSRGB(pLogicalSwapchain->format) : convertToUNORM(pLogicalSwapchain->format);
                return def->factory(pLogicalDevice, format, pLogicalSwapchain->imageExtent, firstImages, secondImages, &effectRegistry, effectName);
            }

            std::vector<PreprocessorDefinition> definitions = effectRegistry.getPreprocessorDefs(effectName);
            if (pLogicalDevice->depthFinder)
                definitions.push_back({"RESHADE_DEPTH_INPUT_IS_REVERSED", pLogicalSwapchain->isDepthReversed ? "1" : "0", "", effectName});

            return std::make_shared<ReshadeEffect>(pLogicalDevice, pLogicalSwapchain->format, pLogicalSwapchain->imageExtent,
                                                   firstImages, secondImages, &effectRegistry, effectName,
                                                   effectRegistry.getEffectFilePath(effectName), definitions);
        }
        catch (const std::exception& e)
        {
            Logger::err("Failed to create effect " + effectName + ": " + e.what());
            effectRegistry.setEffectError(effectName, e.what());
            return std::make_shared<TransferEffect>(
                pLogicalDevice, pLogicalSwapchain->format, pLogicalSwapchain->imageExtent, firstImages, secondImages, pConfig);
        }
    }

    void updateMaskedInput(LogicalSwapchain& swapchain, bool masksHud)
    {
        swapchain.masksHud = masksHud;
        if (!masksHud)
            swapchain.pMaskedInput = nullptr;
        if (!masksHud || swapchain.pMaskedInput)
            return;

        try
        {
            swapchain.pMaskedInput = std::make_shared<MaskedInput>(swapchain.pLogicalDevice, swapchain.swapchainCreateInfo);
        }
        catch (const std::exception& e)
        {
            Logger::err(std::string("Failed to create the images that keep the effects off the HUD: ") + e.what());
            swapchain.masksHud = false;
        }
    }

    // Helper function to create effects for a swapchain
    // This centralizes the effect creation logic used by both initial swapchain setup and hot-reload
    void createEffectsForSwapchain(
        LogicalSwapchain* pLogicalSwapchain,
        LogicalDevice* pLogicalDevice,
        Config* pConfig,
        const std::vector<std::string>& effectStrings)
    {
        pLogicalSwapchain->effectTimes.clear();
        updateMaskedInput(*pLogicalSwapchain, effectRegistry.isHudMasked() && pLogicalDevice->hudFinder && !effectStrings.empty());
        pLogicalSwapchain->readsDepth = std::any_of(
            effectStrings.begin(), effectStrings.end(), [](const std::string& name) { return effectRegistry.readsEffectDepth(name); });
        pLogicalSwapchain->isDepthReversed = pLogicalDevice->depthFinder && pLogicalDevice->depthFinder->isReversed();

        // If no effects, add pass-through so rendering still works
        if (effectStrings.empty())
        {
            std::vector<VkImage> firstImages(pLogicalSwapchain->fakeImages.begin(),
                                             pLogicalSwapchain->fakeImages.begin() + pLogicalSwapchain->imageCount);
            pLogicalSwapchain->effects.push_back(std::shared_ptr<Effect>(new TransferEffect(
                pLogicalDevice, pLogicalSwapchain->format, pLogicalSwapchain->imageExtent,
                firstImages, pLogicalSwapchain->images, pConfig)));
            return;
        }

        for (uint32_t i = 0; i < effectStrings.size(); i++)
        {
            Logger::debug("creating effect " + std::to_string(i) + ": " + effectStrings[i]);

            // The last effect writes to the swapchain if it can
            bool                 canWriteToSwapchain = pLogicalDevice->supportsMutableFormat && !pLogicalSwapchain->masksHud;
            bool                 writesToSwapchain = i == effectStrings.size() - 1 && canWriteToSwapchain;
            std::vector<VkImage> firstImages       = pLogicalSwapchain->getEffectInputImages(i);
            std::vector<VkImage> secondImages      = writesToSwapchain ? pLogicalSwapchain->images : pLogicalSwapchain->getEffectInputImages(i + 1);

            const auto start = std::chrono::steady_clock::now();
            pLogicalSwapchain->effects.push_back(
                createEffect(pLogicalSwapchain, pLogicalDevice, pConfig, effectStrings[i], firstImages, secondImages));
            const std::chrono::duration<float, std::milli> loadTime = std::chrono::steady_clock::now() - start;
            pLogicalSwapchain->effectTimes.push_back({effectStrings[i], loadTime.count(), std::nullopt});
        }

        // If device doesn't support mutable format, add final transfer to swapchain
        if (!pLogicalDevice->supportsMutableFormat && !pLogicalSwapchain->masksHud)
        {
            pLogicalSwapchain->effects.push_back(std::shared_ptr<Effect>(new TransferEffect(
                pLogicalDevice, pLogicalSwapchain->format, pLogicalSwapchain->imageExtent,
                pLogicalSwapchain->getEffectInputImages(effectStrings.size()),
                pLogicalSwapchain->images, pConfig)));
        }
    }

    // Helper function to reload effects for a swapchain (for hot-reload)
    void reloadEffectsForSwapchain(LogicalSwapchain* pLogicalSwapchain, Config* pConfig,
                                   const std::vector<std::string>& activeEffects = {})
    {
        LogicalDevice* pLogicalDevice = pLogicalSwapchain->pLogicalDevice;

        // Wait for GPU to finish
        waitForQueue(pLogicalDevice);

        // Clear effects (command buffers will be freed by reallocateCommandBuffers)
        pLogicalSwapchain->effects.clear();
        pLogicalSwapchain->defaultTransfer.reset();
        pLogicalSwapchain->effectInput.destroy(pLogicalDevice);
        pLogicalSwapchain->effectOutput.destroy(pLogicalDevice);

        // Use provided active effects list directly - no fallback to config
        // Registry is the single source of truth (initialized at first swapchain creation)
        std::vector<std::string> effectStrings = activeEffects;

        Logger::info("reloading " + std::to_string(effectStrings.size()) + " effects");

        // Create effects using centralized helper
        createEffectsForSwapchain(pLogicalSwapchain, pLogicalDevice, pConfig, effectStrings);

        // Create default transfer effect (needed for no-effect command buffers)
        pLogicalSwapchain->defaultTransfer = std::shared_ptr<Effect>(new TransferEffect(
            pLogicalDevice,
            pLogicalSwapchain->format,
            pLogicalSwapchain->imageExtent,
            std::vector<VkImage>(pLogicalSwapchain->fakeImages.begin(), pLogicalSwapchain->fakeImages.begin() + pLogicalSwapchain->imageCount),
            pLogicalSwapchain->images,
            pConfig));

        // Free old command buffers and allocate/write new ones
        reallocateCommandBuffers(pLogicalDevice, pLogicalSwapchain);

        Logger::info("effects reloaded successfully");
    }

    // Reload effects for all swapchains, the config and the registry are shared between devices
    void reloadAllSwapchains(const std::vector<std::string>& activeEffects)
    {
        for (LogicalSwapchain* pLogicalSwapchain : getSwapchains())
        {
            if (!pLogicalSwapchain->fakeImages.empty())
                reloadEffectsForSwapchain(pLogicalSwapchain, pConfig.get(), activeEffects);
        }
    }

    // Build and update overlay state for rendering
    void updateOverlayState(LogicalDevice* pLogicalDevice, const LogicalSwapchain& swapchain, bool effectsEnabled)
    {
        if (!pLogicalDevice->imguiOverlay || !pLogicalDevice->imguiOverlay->isVisible())
            return;

        OverlayState overlayState;
        overlayState.effectNames = effectRegistry.getActiveEffects();

        // No fallback to config - registry is the single source of truth
        // (initialized from config at first swapchain creation)

        getAvailableEffects(pConfig.get(), overlayState.currentConfigEffects,
                            overlayState.defaultConfigEffects, overlayState.effectPaths);
        overlayState.config = pConfig;
        overlayState.configPath = pConfig->getConfigFilePath();
        overlayState.configName = std::filesystem::path(overlayState.configPath).filename().string();
        overlayState.effectsEnabled = effectsEnabled;
        overlayState.effectTimes = swapchain.effectTimes;

        // Ensure all selected effects are in the registry
        for (const auto& effectName : pLogicalDevice->imguiOverlay->getSelectedEffects())
        {
            if (effectRegistry.hasEffect(effectName))
                continue;
            auto pathIt = overlayState.effectPaths.find(effectName);
            std::string effectPath = (pathIt != overlayState.effectPaths.end()) ? pathIt->second : "";
            effectRegistry.ensureEffect(effectName, effectPath);
        }

        // Parameters now read directly from EffectRegistry, no need to pass via state
        pLogicalDevice->imguiOverlay->updateState(std::move(overlayState));
    }

    PresentCommands getPresentCommands(
        LogicalSwapchain& swapchain, const FrameWithoutHud& frame, const DepthFrame& depthFrame, uint32_t index, bool effectsEnabled)
    {
        if (!effectsEnabled)
            return {{swapchain.commandBuffersNoEffect[index]}};

        PresentCommands commands;
        swapchain.depthInput.draw(depthFrame, swapchain.isDepthReversed, commands);
        if (!swapchain.masksHud)
        {
            commands.commandBuffers.push_back(swapchain.commandBuffersEffect[index]);
            return commands;
        }

        const uint32_t inputIndex = swapchain.effectInput.draw(swapchain, frame, index, commands);
        commands.commandBuffers.push_back(swapchain.commandBuffersEffect[inputIndex * swapchain.imageCount + index]);
        swapchain.effectOutput.draw(
            swapchain, frame, inputIndex, swapchain.effectInput.getFlip(), swapchain.effectInput.getColorCurves(), index, commands);
        return commands;
    }

    PresentCommands getCommandsWithoutHud(LogicalSwapchain& swapchain, const FrameWithoutHud& frame, uint32_t index)
    {
        PresentCommands commands;
        if (swapchain.noHudView.prepare(swapchain, swapchain.images, frame, index, commands))
            swapchain.noHudView.draw(frame.place, index, commands);
        else
            commands.commandBuffers.push_back(swapchain.commandBuffersNoEffect[index]);
        return commands;
    }

    // Submit overlay command buffer if visible, returns semaphore to wait on
    VkResult submitOverlayFrame(LogicalDevice* pLogicalDevice, LogicalSwapchain* pSwapchain,
                                uint32_t index, VkSemaphore& outSemaphore)
    {
        outSemaphore = pSwapchain->semaphores[index];  // Default: wait on effects semaphore

        if (!pLogicalDevice->imguiOverlay)
            return VK_SUCCESS;

        VkCommandBuffer overlayCmd = pLogicalDevice->imguiOverlay->recordFrame(
            pSwapchain->imageViews[index], pSwapchain->format,
            pSwapchain->imageExtent.width, pSwapchain->imageExtent.height, pSwapchain->window);

        if (overlayCmd == VK_NULL_HANDLE)
            return VK_SUCCESS;

        VkPipelineStageFlags overlayWaitStage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        VkSubmitInfo overlaySubmit = {};
        overlaySubmit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        overlaySubmit.waitSemaphoreCount = 1;
        overlaySubmit.pWaitSemaphores = &pSwapchain->semaphores[index];
        overlaySubmit.pWaitDstStageMask = &overlayWaitStage;
        overlaySubmit.commandBufferCount = 1;
        overlaySubmit.pCommandBuffers = &overlayCmd;
        overlaySubmit.signalSemaphoreCount = 1;
        overlaySubmit.pSignalSemaphores = &pSwapchain->overlaySemaphores[index];

        VkResult vr = pLogicalDevice->imguiOverlay->submitFrame(overlaySubmit);
        if (vr == VK_SUCCESS)
            outSemaphore = pSwapchain->overlaySemaphores[index];

        return vr;
    }

    VkResult VKAPI_CALL vkBasalt_CreateInstance(const VkInstanceCreateInfo*  pCreateInfo,
                                                const VkAllocationCallbacks* pAllocator,
                                                VkInstance*                  pInstance)
    {
        VkLayerInstanceCreateInfo* layerCreateInfo = (VkLayerInstanceCreateInfo*) pCreateInfo->pNext;

        // step through the chain of pNext until we get to the link info
        while (layerCreateInfo
               && (layerCreateInfo->sType != VK_STRUCTURE_TYPE_LOADER_INSTANCE_CREATE_INFO || layerCreateInfo->function != VK_LAYER_LINK_INFO))
        {
            layerCreateInfo = (VkLayerInstanceCreateInfo*) layerCreateInfo->pNext;
        }

        Logger::trace("vkCreateInstance");

        if (layerCreateInfo == nullptr)
        {
            // No loader instance create info
            return VK_ERROR_INITIALIZATION_FAILED;
        }

        PFN_vkGetInstanceProcAddr gpa = layerCreateInfo->u.pLayerInfo->pfnNextGetInstanceProcAddr;
        // move chain on for next layer
        layerCreateInfo->u.pLayerInfo = layerCreateInfo->u.pLayerInfo->pNext;

        PFN_vkCreateInstance createFunc = (PFN_vkCreateInstance) gpa(VK_NULL_HANDLE, "vkCreateInstance");
        if (!createFunc)
            return VK_ERROR_INITIALIZATION_FAILED;

        VkInstanceCreateInfo modifiedCreateInfo = *pCreateInfo;
        VkApplicationInfo    appInfo;
        if (modifiedCreateInfo.pApplicationInfo)
        {
            appInfo = *(modifiedCreateInfo.pApplicationInfo);
            if (appInfo.apiVersion < VK_API_VERSION_1_1)
            {
                appInfo.apiVersion = VK_API_VERSION_1_1;
            }
        }
        else
        {
            appInfo.sType              = VK_STRUCTURE_TYPE_APPLICATION_INFO;
            appInfo.pNext              = nullptr;
            appInfo.pApplicationName   = nullptr;
            appInfo.applicationVersion = 0;
            appInfo.pEngineName        = nullptr;
            appInfo.engineVersion      = 0;
            appInfo.apiVersion         = VK_API_VERSION_1_1;
        }

        modifiedCreateInfo.pApplicationInfo = &appInfo;
        VkResult ret                        = createFunc(&modifiedCreateInfo, pAllocator, pInstance);
        if (ret != VK_SUCCESS)
            return ret;

        // fetch our own dispatch table for the functions we need, into the next layer
        InstanceDispatch dispatchTable;
        fillDispatchTableInstance(*pInstance, gpa, &dispatchTable);

        // store the table by key
        {
            scoped_lock l(globalLock);
            instanceDispatchMap[GetKey(*pInstance)] = dispatchTable;
            instanceMap[GetKey(*pInstance)]         = *pInstance;
            instanceVersionMap[GetKey(*pInstance)]  = modifiedCreateInfo.pApplicationInfo->apiVersion;
        }

        return ret;
    }

    void VKAPI_CALL vkBasalt_DestroyInstance(VkInstance instance, const VkAllocationCallbacks* pAllocator)
    {
        if (!instance)
            return;

        Logger::trace("vkDestroyInstance");

        PFN_vkDestroyInstance destroyFunc;
        {
            scoped_lock l(globalLock);
            void* key   = GetKey(instance);
            destroyFunc = instanceDispatchMap[key].DestroyInstance;
            instanceDispatchMap.erase(key);
            instanceMap.erase(key);
            instanceVersionMap.erase(key);
        }

        destroyFunc(instance, pAllocator);
    }

    PFN_vkVoidFunction getNextInstanceFunc(VkInstance instance, const char* pName)
    {
        PFN_vkGetInstanceProcAddr getProcAddr;
        {
            scoped_lock l(globalLock);
            auto it     = instanceDispatchMap.find(GetKey(instance));
            getProcAddr = it == instanceDispatchMap.end() ? nullptr : it->second.GetInstanceProcAddr;
        }
        return getProcAddr ? getProcAddr(instance, pName) : nullptr;
    }

    template<typename SurfaceCreateInfo>
    VkResult createSurface(const char*                  pName,
                           VkInstance                   instance,
                           const SurfaceCreateInfo*     pCreateInfo,
                           const VkAllocationCallbacks* pAllocator,
                           VkSurfaceKHR*                pSurface)
    {
        using CreateSurfaceFunc = VkResult(VKAPI_PTR*)(VkInstance, const SurfaceCreateInfo*, const VkAllocationCallbacks*, VkSurfaceKHR*);

        auto     createFunc = (CreateSurfaceFunc) getNextInstanceFunc(instance, pName);
        VkResult result     = createFunc(instance, pCreateInfo, pAllocator, pSurface);
        if (result != VK_SUCCESS)
            return result;

        const GameWindow window = getGameWindow(pCreateInfo);
        Logger::debug(std::string(pName) + (window.wayland ? "" : " window " + std::to_string(window.x11Window)));

        scoped_lock l(globalLock);
        surfaceWindowMap[*pSurface] = window;
        return result;
    }

    VKAPI_ATTR VkResult VKAPI_CALL vkBasalt_CreateXcbSurfaceKHR(VkInstance                       instance,
                                                                const VkXcbSurfaceCreateInfoKHR* pCreateInfo,
                                                                const VkAllocationCallbacks*     pAllocator,
                                                                VkSurfaceKHR*                    pSurface)
    {
        return createSurface("vkCreateXcbSurfaceKHR", instance, pCreateInfo, pAllocator, pSurface);
    }

    VKAPI_ATTR VkResult VKAPI_CALL vkBasalt_CreateXlibSurfaceKHR(VkInstance                        instance,
                                                                 const VkXlibSurfaceCreateInfoKHR* pCreateInfo,
                                                                 const VkAllocationCallbacks*      pAllocator,
                                                                 VkSurfaceKHR*                     pSurface)
    {
        return createSurface("vkCreateXlibSurfaceKHR", instance, pCreateInfo, pAllocator, pSurface);
    }

    VKAPI_ATTR VkResult VKAPI_CALL vkBasalt_CreateWaylandSurfaceKHR(VkInstance                           instance,
                                                                    const VkWaylandSurfaceCreateInfoKHR* pCreateInfo,
                                                                    const VkAllocationCallbacks*         pAllocator,
                                                                    VkSurfaceKHR*                        pSurface)
    {
        return createSurface("vkCreateWaylandSurfaceKHR", instance, pCreateInfo, pAllocator, pSurface);
    }

    VKAPI_ATTR void VKAPI_CALL vkBasalt_DestroySurfaceKHR(VkInstance instance, VkSurfaceKHR surface, const VkAllocationCallbacks* pAllocator)
    {
        {
            scoped_lock l(globalLock);
            surfaceWindowMap.erase(surface);
        }

        auto destroyFunc = (PFN_vkDestroySurfaceKHR) getNextInstanceFunc(instance, "vkDestroySurfaceKHR");
        destroyFunc(instance, surface, pAllocator);
    }

    // Returns null if there is no struct of that type
    VkBaseOutStructure* findStructBefore(VkStructureType type, void* pFirst)
    {
        auto* pStruct = (VkBaseOutStructure*) pFirst;
        while (pStruct->pNext && pStruct->pNext->sType != type)
            pStruct = pStruct->pNext;
        return pStruct->pNext ? pStruct : nullptr;
    }

    VkPhysicalDeviceFeatures2* findFeatures2(const void* pNext)
    {
        auto* pStruct = (VkBaseOutStructure*) pNext;
        while (pStruct && pStruct->sType != VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2)
            pStruct = pStruct->pNext;
        return (VkPhysicalDeviceFeatures2*) pStruct;
    }

    VkResult VKAPI_CALL vkBasalt_CreateDevice(VkPhysicalDevice             physicalDevice,
                                              const VkDeviceCreateInfo*    pCreateInfo,
                                              const VkAllocationCallbacks* pAllocator,
                                              VkDevice*                    pDevice)
    {
        Logger::trace("vkCreateDevice");
        VkLayerDeviceCreateInfo* layerCreateInfo = (VkLayerDeviceCreateInfo*) pCreateInfo->pNext;

        // step through the chain of pNext until we get to the link info
        while (layerCreateInfo
               && (layerCreateInfo->sType != VK_STRUCTURE_TYPE_LOADER_DEVICE_CREATE_INFO || layerCreateInfo->function != VK_LAYER_LINK_INFO))
        {
            layerCreateInfo = (VkLayerDeviceCreateInfo*) layerCreateInfo->pNext;
        }

        if (layerCreateInfo == nullptr)
        {
            // No loader instance create info
            return VK_ERROR_INITIALIZATION_FAILED;
        }

        PFN_vkGetInstanceProcAddr gipa = layerCreateInfo->u.pLayerInfo->pfnNextGetInstanceProcAddr;
        PFN_vkGetDeviceProcAddr   gdpa = layerCreateInfo->u.pLayerInfo->pfnNextGetDeviceProcAddr;
        // move chain on for next layer
        layerCreateInfo->u.pLayerInfo = layerCreateInfo->u.pLayerInfo->pNext;

        InstanceDispatch instanceDispatch;
        VkInstance       instance;
        uint32_t         instanceVersion;
        {
            scoped_lock l(globalLock);
            void* key        = GetKey(physicalDevice);
            instanceDispatch = instanceDispatchMap[key];
            instance         = instanceMap[key];
            instanceVersion  = instanceVersionMap[key];
        }

        PFN_vkCreateDevice createFunc = (PFN_vkCreateDevice) gipa(instance, "vkCreateDevice");
        if (!createFunc)
            return VK_ERROR_INITIALIZATION_FAILED;

        // check and activate extentions
        uint32_t extensionCount = 0;

        instanceDispatch.EnumerateDeviceExtensionProperties(physicalDevice, nullptr, &extensionCount, nullptr);
        std::vector<VkExtensionProperties> extensionProperties(extensionCount);
        instanceDispatch.EnumerateDeviceExtensionProperties(physicalDevice, nullptr, &extensionCount, extensionProperties.data());

        bool supportsMutableFormat = false;
        for (VkExtensionProperties properties : extensionProperties)
        {
            if (properties.extensionName == std::string("VK_KHR_swapchain_mutable_format"))
            {
                Logger::debug("device supports VK_KHR_swapchain_mutable_format");
                supportsMutableFormat = true;
                break;
            }
        }

        VkPhysicalDeviceProperties deviceProps;
        instanceDispatch.GetPhysicalDeviceProperties(physicalDevice, &deviceProps);

        VkDeviceCreateInfo       modifiedCreateInfo = *pCreateInfo;
        std::vector<const char*> enabledExtensionNames;
        if (modifiedCreateInfo.enabledExtensionCount)
        {
            enabledExtensionNames = std::vector<const char*>(modifiedCreateInfo.ppEnabledExtensionNames,
                                                             modifiedCreateInfo.ppEnabledExtensionNames + modifiedCreateInfo.enabledExtensionCount);
        }

        // VK_KHR_swapchain_mutable_format requires VK_KHR_swapchain, which devices that don't present leave out
        supportsMutableFormat &= std::any_of(enabledExtensionNames.begin(), enabledExtensionNames.end(),
                                             [](const char* name) { return !std::strcmp(name, "VK_KHR_swapchain"); });
        if (supportsMutableFormat)
        {
            Logger::debug("activating mutable_format");
            addUniqueCString(enabledExtensionNames, "VK_KHR_swapchain_mutable_format");
        }
        if (deviceProps.apiVersion < VK_API_VERSION_1_2 || instanceVersion < VK_API_VERSION_1_2)
        {
            addUniqueCString(enabledExtensionNames, "VK_KHR_image_format_list");
        }
        modifiedCreateInfo.ppEnabledExtensionNames = enabledExtensionNames.data();
        modifiedCreateInfo.enabledExtensionCount   = enabledExtensionNames.size();

        // Active needed Features
        VkPhysicalDeviceFeatures deviceFeatures = {};
        if (modifiedCreateInfo.pEnabledFeatures)
        {
            deviceFeatures = *(modifiedCreateInfo.pEnabledFeatures);
        }
        deviceFeatures.shaderImageGatherExtended = VK_TRUE;

        // Shaders can blend differently for each render target
        VkPhysicalDeviceFeatures supportedFeatures;
        instanceDispatch.GetPhysicalDeviceFeatures(physicalDevice, &supportedFeatures);
        deviceFeatures.independentBlend = supportedFeatures.independentBlend;

        // PanelFinder counts pixels
        deviceFeatures.occlusionQueryPrecise = supportedFeatures.occlusionQueryPrecise;

        // Compute shaders of effects write to formats like RG16F
        deviceFeatures.shaderStorageImageExtendedFormats = supportedFeatures.shaderStorageImageExtendedFormats;

        // Storages that a compute shader passes to a function don't have a format
        deviceFeatures.shaderStorageImageReadWithoutFormat  = supportedFeatures.shaderStorageImageReadWithoutFormat;
        deviceFeatures.shaderStorageImageWriteWithoutFormat = supportedFeatures.shaderStorageImageWriteWithoutFormat;

        // pEnabledFeatures has to stay NULL if the game uses VkPhysicalDeviceFeatures2 (VUID-VkDeviceCreateInfo-pNext-00373)
        VkPhysicalDeviceFeatures2* pFeatures2 = findFeatures2(pCreateInfo->pNext);
        if (!pFeatures2)
            modifiedCreateInfo.pEnabledFeatures = &deviceFeatures;
        if (pFeatures2 && !pFeatures2->features.shaderImageGatherExtended)
            pFeatures2->features.shaderImageGatherExtended = VK_TRUE;
        if (pFeatures2 && !pFeatures2->features.independentBlend)
            pFeatures2->features.independentBlend = supportedFeatures.independentBlend;
        if (pFeatures2 && !pFeatures2->features.occlusionQueryPrecise)
            pFeatures2->features.occlusionQueryPrecise = supportedFeatures.occlusionQueryPrecise;
        if (pFeatures2 && !pFeatures2->features.shaderStorageImageExtendedFormats)
            pFeatures2->features.shaderStorageImageExtendedFormats = supportedFeatures.shaderStorageImageExtendedFormats;
        if (pFeatures2 && !pFeatures2->features.shaderStorageImageReadWithoutFormat)
            pFeatures2->features.shaderStorageImageReadWithoutFormat = supportedFeatures.shaderStorageImageReadWithoutFormat;
        if (pFeatures2 && !pFeatures2->features.shaderStorageImageWriteWithoutFormat)
            pFeatures2->features.shaderStorageImageWriteWithoutFormat = supportedFeatures.shaderStorageImageWriteWithoutFormat;

        VkResult ret = createFunc(physicalDevice, &modifiedCreateInfo, pAllocator, pDevice);

        if (ret != VK_SUCCESS)
            return ret;

        std::shared_ptr<LogicalDevice> pLogicalDevice(new LogicalDevice());
        pLogicalDevice->vki                   = instanceDispatch;
        pLogicalDevice->device                = *pDevice;
        pLogicalDevice->physicalDevice        = physicalDevice;
        pLogicalDevice->instance              = instance;
        pLogicalDevice->queue                 = VK_NULL_HANDLE;
        pLogicalDevice->queueFamilyIndex      = 0;
        pLogicalDevice->commandPool           = VK_NULL_HANDLE;
        pLogicalDevice->supportsMutableFormat = supportsMutableFormat;
        pLogicalDevice->supportsPreciseQueries = supportedFeatures.occlusionQueryPrecise;
        pLogicalDevice->supportsCompute        = false;
        pLogicalDevice->supportsStorageWithoutFormat = supportedFeatures.shaderStorageImageReadWithoutFormat
                                                       && supportedFeatures.shaderStorageImageWriteWithoutFormat;

        fillDispatchTableDevice(*pDevice, gdpa, &pLogicalDevice->vkd);

        uint32_t count;

        pLogicalDevice->vki.GetPhysicalDeviceQueueFamilyProperties(pLogicalDevice->physicalDevice, &count, nullptr);

        std::vector<VkQueueFamilyProperties> queueProperties(count);

        pLogicalDevice->vki.GetPhysicalDeviceQueueFamilyProperties(pLogicalDevice->physicalDevice, &count, queueProperties.data());
        for (uint32_t i = 0; i < pCreateInfo->queueCreateInfoCount; i++)
        {
            auto& queueInfo = pCreateInfo->pQueueCreateInfos[i];
            if ((queueProperties[queueInfo.queueFamilyIndex].queueFlags & VK_QUEUE_GRAPHICS_BIT))
            {
                pLogicalDevice->vkd.GetDeviceQueue(pLogicalDevice->device, queueInfo.queueFamilyIndex, 0, &pLogicalDevice->queue);

                VkCommandPoolCreateInfo commandPoolCreateInfo;
                commandPoolCreateInfo.sType            = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
                commandPoolCreateInfo.pNext            = nullptr;
                commandPoolCreateInfo.flags            = 0;
                commandPoolCreateInfo.queueFamilyIndex = queueInfo.queueFamilyIndex;

                Logger::debug("Found graphics capable queue");
                pLogicalDevice->vkd.CreateCommandPool(pLogicalDevice->device, &commandPoolCreateInfo, nullptr, &pLogicalDevice->commandPool);
                pLogicalDevice->queueFamilyIndex = queueInfo.queueFamilyIndex;
                pLogicalDevice->supportsCompute  = supportedFeatures.shaderStorageImageExtendedFormats
                                                  && (queueProperties[queueInfo.queueFamilyIndex].queueFlags & VK_QUEUE_COMPUTE_BIT);

                initializeDispatchTable(pLogicalDevice->queue, pLogicalDevice->device);

                break;
            }
        }

        if (!pLogicalDevice->queue)
            Logger::err("Did not find a graphics queue!");

        if (FrameRecorder::isEnabled())
            pLogicalDevice->hudFinder = std::make_unique<HudFinder>(pLogicalDevice.get());
        if (DepthFinder::isEnabled())
            pLogicalDevice->depthFinder = std::make_unique<DepthFinder>(pLogicalDevice.get());

        scoped_lock l(globalLock);
        deviceMap[GetKey(*pDevice)] = pLogicalDevice;

        return VK_SUCCESS;
    }

    void VKAPI_CALL vkBasalt_DestroyDevice(VkDevice device, const VkAllocationCallbacks* pAllocator)
    {
        if (!device)
            return;

        Logger::trace("vkDestroyDevice");

        std::shared_ptr<LogicalDevice> pLogicalDevice;
        {
            scoped_lock l(globalLock);
            void* key      = GetKey(device);
            pLogicalDevice = deviceMap[key];
            deviceMap.erase(key);
        }

        // Destroy ImGui overlay before device (it uses device resources)
        if (pLogicalDevice->imguiOverlay)
        {
            scoped_lock l(effectLock);
            pLogicalDevice->imguiOverlay.reset();
        }

        // They have images of this device
        removeCommandBuffersOf(pLogicalDevice.get());
        pLogicalDevice->hudFinder.reset();
        pLogicalDevice->depthFinder.reset();

        if (pLogicalDevice->commandPool != VK_NULL_HANDLE)
        {
            Logger::debug("DestroyCommandPool");
            pLogicalDevice->vkd.DestroyCommandPool(device, pLogicalDevice->commandPool, nullptr);
        }

        pLogicalDevice->vkd.DestroyDevice(device, pAllocator);
    }

    VKAPI_ATTR VkResult VKAPI_CALL vkBasalt_CreateSwapchainKHR(VkDevice                        device,
                                                               const VkSwapchainCreateInfoKHR* pCreateInfo,
                                                               const VkAllocationCallbacks*    pAllocator,
                                                               VkSwapchainKHR*                 pSwapchain)
    {
        Logger::trace("vkCreateSwapchainKHR");

        LogicalDevice* pLogicalDevice = findDevice(device);

        // Effects need a graphics queue
        if (!pLogicalDevice->queue)
            return pLogicalDevice->vkd.CreateSwapchainKHR(device, pCreateInfo, pAllocator, pSwapchain);

        VkSwapchainCreateInfoKHR modifiedCreateInfo = *pCreateInfo;

        VkFormat format = modifiedCreateInfo.imageFormat;

        VkFormat srgbFormat  = isSRGB(format) ? format : convertToSRGB(format);
        VkFormat unormFormat = isSRGB(format) ? convertToUNORM(format) : format;
        Logger::debug(std::to_string(srgbFormat) + " " + std::to_string(unormFormat));

        VkFormat formats[] = {unormFormat, srgbFormat};

        // Vulkan allows only one format list. Ours replaces the game's, because only vkBasalt uses the images of this swapchain.
        VkBaseOutStructure* pBeforeGameList = nullptr;
        VkBaseOutStructure* pGameList       = nullptr;

        VkImageFormatListCreateInfoKHR imageFormatListCreateInfo;
        if (pLogicalDevice->supportsMutableFormat)
        {
            pBeforeGameList = findStructBefore(VK_STRUCTURE_TYPE_IMAGE_FORMAT_LIST_CREATE_INFO_KHR, &modifiedCreateInfo);
            if (pBeforeGameList)
            {
                pGameList              = pBeforeGameList->pNext;
                pBeforeGameList->pNext = pGameList->pNext;
            }

            modifiedCreateInfo.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT
                                            | VK_IMAGE_USAGE_SAMPLED_BIT; // we want to use the swapchain images as output of the graphics pipeline
            modifiedCreateInfo.flags |= VK_SWAPCHAIN_CREATE_MUTABLE_FORMAT_BIT_KHR;
            // TODO what if the application already uses multiple formats for the swapchain?

            imageFormatListCreateInfo.sType           = VK_STRUCTURE_TYPE_IMAGE_FORMAT_LIST_CREATE_INFO_KHR;
            imageFormatListCreateInfo.pNext           = modifiedCreateInfo.pNext;
            imageFormatListCreateInfo.viewFormatCount = (srgbFormat == unormFormat) ? 1 : 2;
            imageFormatListCreateInfo.pViewFormats    = formats;

            modifiedCreateInfo.pNext = &imageFormatListCreateInfo;
        }

        modifiedCreateInfo.imageUsage |= VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;

        Logger::debug("format " + std::to_string(modifiedCreateInfo.imageFormat));
        std::shared_ptr<LogicalSwapchain> pLogicalSwapchain(new LogicalSwapchain());
        pLogicalSwapchain->pLogicalDevice      = pLogicalDevice;
        pLogicalSwapchain->swapchainCreateInfo = *pCreateInfo;
        pLogicalSwapchain->imageExtent         = modifiedCreateInfo.imageExtent;
        pLogicalSwapchain->format              = modifiedCreateInfo.imageFormat;
        pLogicalSwapchain->imageCount          = 0;

        // The pointers in pCreateInfo are only valid during this call, and the queue families only for concurrent sharing
        if (pCreateInfo->imageSharingMode == VK_SHARING_MODE_CONCURRENT)
            pLogicalSwapchain->queueFamilyIndices.assign(pCreateInfo->pQueueFamilyIndices,
                                                         pCreateInfo->pQueueFamilyIndices + pCreateInfo->queueFamilyIndexCount);
        pLogicalSwapchain->swapchainCreateInfo.pNext                 = nullptr;
        pLogicalSwapchain->swapchainCreateInfo.queueFamilyIndexCount = pLogicalSwapchain->queueFamilyIndices.size();
        pLogicalSwapchain->swapchainCreateInfo.pQueueFamilyIndices   = pLogicalSwapchain->queueFamilyIndices.data();

        VkResult result = pLogicalDevice->vkd.CreateSwapchainKHR(device, &modifiedCreateInfo, pAllocator, pSwapchain);
        if (pBeforeGameList)
            pBeforeGameList->pNext = pGameList; // It can be a struct of the game
        if (result != VK_SUCCESS)
            return result;

        scoped_lock l(globalLock);
        auto        surfaceWindow = surfaceWindowMap.find(pCreateInfo->surface);
        if (surfaceWindow != surfaceWindowMap.end())
            pLogicalSwapchain->window = surfaceWindow->second;
        swapchainMap[*pSwapchain] = pLogicalSwapchain;

        return result;
    }

    VKAPI_ATTR VkResult VKAPI_CALL vkBasalt_GetSwapchainImagesKHR(VkDevice       device,
                                                                  VkSwapchainKHR swapchain,
                                                                  uint32_t*      pCount,
                                                                  VkImage*       pSwapchainImages)
    {
        Logger::trace("vkGetSwapchainImagesKHR " + std::to_string(*pCount));

        LogicalDevice* pLogicalDevice = findDevice(device);

        if (pSwapchainImages == nullptr)
        {
            return pLogicalDevice->vkd.GetSwapchainImagesKHR(device, swapchain, pCount, pSwapchainImages);
        }

        LogicalSwapchain* pLogicalSwapchain = findSwapchain(swapchain);
        if (!pLogicalSwapchain)
            return pLogicalDevice->vkd.GetSwapchainImagesKHR(device, swapchain, pCount, pSwapchainImages);

        scoped_lock l(effectLock);

        // If the images got already requested once, return them again instead of creating new images
        if (pLogicalSwapchain->fakeImages.size())
        {
            *pCount = std::min<uint32_t>(*pCount, pLogicalSwapchain->imageCount);
            std::memcpy(pSwapchainImages, pLogicalSwapchain->fakeImages.data(), sizeof(VkImage) * (*pCount));
            return *pCount < pLogicalSwapchain->imageCount ? VK_INCOMPLETE : VK_SUCCESS;
        }

        uint32_t imageCount = 0;
        pLogicalDevice->vkd.GetSwapchainImagesKHR(device, swapchain, &imageCount, nullptr);

        try
        {
            pLogicalSwapchain->fakeImages = createFakeSwapchainImages(
                pLogicalDevice, pLogicalSwapchain->swapchainCreateInfo, imageCount + INTERMEDIATE_IMAGE_COUNT, pLogicalSwapchain->fakeImageMemory);
        }
        catch (const std::exception& e)
        {
            Logger::err(std::string("Failed to create the fake swapchain images: ") + e.what());
            return VK_ERROR_OUT_OF_DEVICE_MEMORY;
        }
        Logger::debug("created fake swapchain images");

        for (uint32_t i = 0; FrameRecorder::isEnabled() && i < imageCount; i++)
            frameRecorder.objects.addSwapchainImage(pLogicalSwapchain->fakeImages[i], pLogicalSwapchain->imageExtent, pLogicalSwapchain->format);

        pLogicalSwapchain->imageCount = imageCount;
        pLogicalSwapchain->images.resize(pLogicalSwapchain->imageCount);
        pLogicalDevice->vkd.GetSwapchainImagesKHR(device, swapchain, &pLogicalSwapchain->imageCount, pLogicalSwapchain->images.data());

        // Create image views for overlay rendering
        pLogicalSwapchain->imageViews.resize(pLogicalSwapchain->imageCount);
        for (uint32_t i = 0; i < pLogicalSwapchain->imageCount; i++)
        {
            VkImageViewCreateInfo viewInfo = {};
            viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
            viewInfo.image = pLogicalSwapchain->images[i];
            viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
            viewInfo.format = pLogicalSwapchain->format;
            viewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            viewInfo.subresourceRange.baseMipLevel = 0;
            viewInfo.subresourceRange.levelCount = 1;
            viewInfo.subresourceRange.baseArrayLayer = 0;
            viewInfo.subresourceRange.layerCount = 1;
            pLogicalDevice->vkd.CreateImageView(pLogicalDevice->device, &viewInfo, nullptr, &pLogicalSwapchain->imageViews[i]);
        }

        // Initialize registry from config on first run (before calculating effect slots)
        bool isFirstRun = !effectRegistry.isInitializedFromConfig();
        if (isFirstRun)
            effectRegistry.initializeSelectedEffectsFromConfig();

        const std::vector<std::string> activeEffects = effectRegistry.getActiveEffects();

        if (!isFirstRun && !activeEffects.empty())
        {
            // Resize with effects - use pass-through and debounce for smooth resize
            Logger::debug("using pass-through during resize, will restore effects after debounce");
            std::vector<VkImage> firstImages(pLogicalSwapchain->fakeImages.begin(),
                                             pLogicalSwapchain->fakeImages.begin() + pLogicalSwapchain->imageCount);
            pLogicalSwapchain->effects.push_back(std::shared_ptr<Effect>(new TransferEffect(
                pLogicalDevice, pLogicalSwapchain->format, pLogicalSwapchain->imageExtent,
                firstImages, pLogicalSwapchain->images, pConfig.get())));

            resizeDebounce.pending = true;
            resizeDebounce.lastResizeTime = std::chrono::steady_clock::now();
        }
        else
        {
            // First run OR empty effects - create effects from registry
            createEffectsForSwapchain(pLogicalSwapchain, pLogicalDevice, pConfig.get(), activeEffects);
        }

        Logger::debug("active effect count: " + std::to_string(activeEffects.size()));
        Logger::debug("effect count: " + std::to_string(pLogicalSwapchain->effects.size()));

        createEffectCommandBuffers(pLogicalDevice, pLogicalSwapchain);
        Logger::debug("wrote CommandBuffers " + std::to_string(pLogicalSwapchain->commandBuffersEffect.size()) + " for swapchain "
                      + convertToString(swapchain));

        pLogicalSwapchain->semaphores = createSemaphores(pLogicalDevice, pLogicalSwapchain->imageCount);
        pLogicalSwapchain->overlaySemaphores = createSemaphores(pLogicalDevice, pLogicalSwapchain->imageCount);
        Logger::debug("created semaphores");
        for (unsigned int i = 0; i < pLogicalSwapchain->imageCount; i++)
        {
            Logger::debug(std::to_string(i) + " written commandbuffer " + convertToString(pLogicalSwapchain->commandBuffersEffect[i]));
        }
        Logger::trace("vkGetSwapchainImagesKHR");

        pLogicalSwapchain->defaultTransfer = std::shared_ptr<Effect>(new TransferEffect(
            pLogicalDevice,
            pLogicalSwapchain->format,
            pLogicalSwapchain->imageExtent,
            std::vector<VkImage>(pLogicalSwapchain->fakeImages.begin(), pLogicalSwapchain->fakeImages.begin() + pLogicalSwapchain->imageCount),
            pLogicalSwapchain->images,
            pConfig.get()));

        pLogicalSwapchain->commandBuffersNoEffect = allocateCommandBuffer(pLogicalDevice, pLogicalSwapchain->imageCount);

        writeCommandBuffers(pLogicalDevice,
                            {pLogicalSwapchain->defaultTransfer},
                            VK_NULL_HANDLE,
                            pLogicalSwapchain->commandBuffersNoEffect);

        for (unsigned int i = 0; i < pLogicalSwapchain->imageCount; i++)
        {
            Logger::debug(std::to_string(i) + " written commandbuffer " + convertToString(pLogicalSwapchain->commandBuffersNoEffect[i]));
        }

        // Create ImGui overlay at device level (if not already created)
        // This survives swapchain recreation during resize
        if (!pLogicalDevice->imguiOverlay)
        {
            if (!pLogicalDevice->overlayPersistentState)
                pLogicalDevice->overlayPersistentState = std::make_unique<OverlayPersistentState>();
            pLogicalDevice->imguiOverlay = std::make_unique<ImGuiOverlay>(
                pLogicalDevice, pLogicalSwapchain->format, pLogicalDevice->overlayPersistentState.get());
            // Set the effect registry pointer (single source of truth for enabled states)
            pLogicalDevice->imguiOverlay->setEffectRegistry(&effectRegistry);

            // Initialize input blocking (captures the mouse while the overlay is visible)
            static bool inputBlockerInited = false;
            if (!inputBlockerInited)
            {
                initInputBlocker(settingsManager.getOverlayBlockInput());
                inputBlockerInited = true;
            }
        }

        *pCount = std::min<uint32_t>(*pCount, pLogicalSwapchain->imageCount);
        std::memcpy(pSwapchainImages, pLogicalSwapchain->fakeImages.data(), sizeof(VkImage) * (*pCount));
        return *pCount < pLogicalSwapchain->imageCount ? VK_INCOMPLETE : VK_SUCCESS;
    }

    VkResult presentToNextLayer(LogicalDevice* pLogicalDevice, VkQueue queue, const VkPresentInfoKHR* pPresentInfo)
    {
        auto lock = lockQueue(pLogicalDevice, queue);
        return pLogicalDevice->vkd.QueuePresentKHR(queue, pPresentInfo);
    }

    VKAPI_ATTR VkResult VKAPI_CALL vkBasalt_QueuePresentKHR(VkQueue queue, const VkPresentInfoKHR* pPresentInfo)
    {
        LogicalDevice* pLogicalDevice = findDevice(queue);

        std::unique_lock<std::mutex> l(effectLock);

        // Keybindings - read from settingsManager (can be updated when settings are saved)
        static uint32_t keySymbol = convertToKeySym(settingsManager.getToggleKey());
        static uint32_t reloadKeySymbol = convertToKeySym(settingsManager.getReloadKey());
        static uint32_t overlayKeySymbol = convertToKeySym(settingsManager.getOverlayKey());
        static GamepadButtons overlayButtons = parseButtonNames(settingsManager.getOverlayGamepadButtons());
        static bool initLogged = false;

        static bool pressed       = false;
        static bool presentEffect = settingsManager.getEnableOnLaunch();
        static bool reloadPressed = false;
        static bool overlayPressed = false;
        static bool overlayButtonsPressed = false;

        LogicalSwapchain* pFirstSwapchain = findSwapchain(pPresentInfo->pSwapchains[0]);
        const GameWindow  gameWindow      = pFirstSwapchain ? pFirstSwapchain->window : GameWindow();
        if (pFirstSwapchain)
            frameRecorder.present(pFirstSwapchain->imageExtent, pFirstSwapchain->format);
        FrameWithoutHud frameWithoutHud;
        const bool showsWithoutHud = pLogicalDevice->imguiOverlay && pLogicalDevice->imguiOverlay->showsWithoutHud();
        if (pFirstSwapchain && pLogicalDevice->hudFinder)
        {
            const bool isHudMasked = effectRegistry.isHudMasked();
            pLogicalDevice->hudFinder->setActive(showsWithoutHud || isHudMasked,
                                                 isHudMasked && effectRegistry.showsEffectsBehindHud(),
                                                 isHudMasked && effectRegistry.adjustsToColorCorrection());
            frameWithoutHud = pLogicalDevice->hudFinder->present(pFirstSwapchain->imageExtent, pFirstSwapchain->format, pFirstSwapchain->pMaskedInput);
        }
        DepthFrame depthFrame;
        if (pFirstSwapchain && pLogicalDevice->depthFinder)
        {
            pLogicalDevice->depthFinder->setActive(pFirstSwapchain->readsDepth);
            depthFrame = pLogicalDevice->depthFinder->present(pFirstSwapchain->imageExtent);
            updateDepthInput(*pFirstSwapchain, depthFrame.pCopy);
        }
        if (gameWindow.wayland)
        {
            const VkExtent2D& extent           = pFirstSwapchain->imageExtent;
            const bool        isOverlayVisible = pLogicalDevice->imguiOverlay && pLogicalDevice->imguiOverlay->isVisible();
            gameWindow.wayland->update({(double) extent.width, (double) extent.height}, isOverlayVisible, settingsManager.getOverlayBlockInput());
        }
        updateKeys(gameWindow);

        // Check if settings were saved (re-read from settingsManager which is already updated by UI)
        if (pLogicalDevice->imguiOverlay && pLogicalDevice->imguiOverlay->hasSettingsSaved())
        {
            // settingsManager is already updated by the UI, just re-read the values
            keySymbol = convertToKeySym(settingsManager.getToggleKey());
            reloadKeySymbol = convertToKeySym(settingsManager.getReloadKey());
            overlayKeySymbol = convertToKeySym(settingsManager.getOverlayKey());
            overlayButtons = parseButtonNames(settingsManager.getOverlayGamepadButtons());
            initInputBlocker(settingsManager.getOverlayBlockInput());
            pLogicalDevice->imguiOverlay->clearSettingsSaved();
            pBaseConfig->updateLastModifiedTime(); // Not reload, it can have lines of pasted effects
            Logger::info("Settings reloaded from SettingsManager");
        }

        // Check if shader paths were changed (refresh available effects list)
        if (pLogicalDevice->imguiOverlay && pLogicalDevice->imguiOverlay->hasShaderPathsChanged())
        {
            cachedEffects.initialized = false;  // Force re-scan of available effects
            pLogicalDevice->imguiOverlay->clearShaderPathsChanged();
            Logger::info("Shader paths changed, effect list refreshed");
        }

        if (!initLogged)
        {
            Logger::info("hot-reload initialized, config: " + pConfig->getConfigFilePath());
            initLogged = true;
        }

        // Toggle effect on/off (keyboard)
        if (handleKeyPress(keySymbol, pressed, gameWindow))
            presentEffect = !presentEffect;

        if (pLogicalDevice->imguiOverlay && pLogicalDevice->imguiOverlay->hasPendingSnapshot())
        {
            restoreEffects(pLogicalDevice->imguiOverlay->takePendingSnapshot());
            pLogicalDevice->imguiOverlay->markDirty();
        }

        // Hot-reload: check for key press or config file change
        bool shouldReload = false;
        if (handleKeyPress(reloadKeySymbol, reloadPressed, gameWindow))
        {
            Logger::debug("reload key pressed");
            effectRegistry.retryFailedEffects();
            shouldReload = true;
        }
        const bool configChanged = pConfig->hasConfigChanged();
        if (configChanged)
        {
            Logger::debug("config file changed detected");
            shouldReload = true;
        }

        // Toggle overlay on/off
        if (handleKeyPress(overlayKeySymbol, overlayPressed, gameWindow) && pLogicalDevice->imguiOverlay)
            pLogicalDevice->imguiOverlay->toggle();
        if (pLogicalDevice->imguiOverlay && (overlayButtons || pLogicalDevice->imguiOverlay->isVisible()))
            updateGamepads();
        const bool isGamepadShortcut = overlayButtons && isNewPress(areButtonsHeld(overlayButtons), overlayButtonsPressed, gameWindow);
        if (isGamepadShortcut && pLogicalDevice->imguiOverlay && !pLogicalDevice->imguiOverlay->isRecordingGamepadShortcut())
        {
            pLogicalDevice->imguiOverlay->toggle();
            pLogicalDevice->imguiOverlay->ignoreHeldGamepadButtons();
        }

        // Toggle effects on/off via overlay checkbox
        if (pLogicalDevice->imguiOverlay && pLogicalDevice->imguiOverlay->hasToggleEffectsRequest())
        {
            presentEffect = !presentEffect;
            pLogicalDevice->imguiOverlay->clearToggleEffectsRequest();
        }

        if (pLogicalDevice->imguiOverlay && pLogicalDevice->imguiOverlay->hasModifiedParams())
        {
            // If we're loading a new config, don't apply old params - just trigger reload
            if (!pLogicalDevice->imguiOverlay->hasPendingConfig())
                applyOverlayParams(pLogicalDevice);

            pLogicalDevice->imguiOverlay->clearApplyRequest();
            shouldReload = true;
        }

        if (shouldReload)
        {
            Logger::info("hot-reloading config and effects...");

            // Check if overlay wants to load a different config
            if (pLogicalDevice->imguiOverlay && pLogicalDevice->imguiOverlay->hasPendingConfig())
            {
                switchConfig(pLogicalDevice->imguiOverlay->takePendingConfig());
                // Update overlay with effects from the new config
                std::vector<std::string> newEffects = pConfig->getOption<std::vector<std::string>>("effects", {});
                std::vector<std::string> disabledEffects = pConfig->getOption<std::vector<std::string>>("disabledEffects", {});
                pLogicalDevice->imguiOverlay->setSelectedEffects(newEffects, disabledEffects);
                pLogicalDevice->imguiOverlay->markDirty();  // Defer reload via debounce
            }
            else
            {
                if (configChanged)
                    reloadConfig();
                if (configChanged && pLogicalDevice->imguiOverlay)
                    pLogicalDevice->imguiOverlay->checkEffectHistory();
                cachedEffects.initialized = false;
                cachedParams.dirty = true;

                reloadAllSwapchains(effectRegistry.getActiveEffects());
            }
        }

        // Check for debounced resize reload (separate from config reload)
        auto resizeElapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - resizeDebounce.lastResizeTime).count();

        if (resizeDebounce.pending && resizeElapsed >= RESIZE_DEBOUNCE_MS)
        {
            Logger::info("debounced resize reload after " + std::to_string(resizeElapsed) + "ms");
            resizeDebounce.pending = false;

            reloadAllSwapchains(effectRegistry.getActiveEffects());
        }

        const DepthFinder* pDepthFinder = pLogicalDevice->depthFinder.get();
        if (pFirstSwapchain && pFirstSwapchain->readsDepth && pDepthFinder && pFirstSwapchain->isDepthReversed != pDepthFinder->isReversed())
            reloadAllSwapchains(effectRegistry.getActiveEffects());

        bool hasUnknownSwapchain = std::any_of(pPresentInfo->pSwapchains,
                                               pPresentInfo->pSwapchains + pPresentInfo->swapchainCount,
                                               [](VkSwapchainKHR swapchain) { return !findSwapchain(swapchain); });
        if (hasUnknownSwapchain)
        {
            l.unlock();
            return presentToNextLayer(pLogicalDevice, queue, pPresentInfo);
        }

        std::vector<VkSemaphore> presentSemaphores;
        presentSemaphores.reserve(pPresentInfo->swapchainCount);

        std::vector<VkPipelineStageFlags> waitStages(pPresentInfo->waitSemaphoreCount, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);

        for (unsigned int i = 0; i < pPresentInfo->swapchainCount; i++)
        {
            uint32_t          index             = pPresentInfo->pImageIndices[i];
            VkSwapchainKHR    swapchain         = pPresentInfo->pSwapchains[i];
            LogicalSwapchain* pLogicalSwapchain = findSwapchain(swapchain);

            // Update all effects for this frame
            for (auto& effect : pLogicalSwapchain->effects)
                effect->updateEffect();

            const FrameWithoutHud& frame        = i == 0 ? frameWithoutHud : FrameWithoutHud();
            const DepthFrame&      depth        = i == 0 ? depthFrame : DepthFrame();
            const bool             isWithoutHud = showsWithoutHud && frame.pCopy;
            const bool             showsEffects = presentEffect && !isWithoutHud;
            if (showsEffects)
                stopTechniques(*pLogicalSwapchain);

            const PresentCommands  commands     = isWithoutHud ? getCommandsWithoutHud(*pLogicalSwapchain, frame, index)
                                                               : getPresentCommands(*pLogicalSwapchain, frame, depth, index, presentEffect);

            // Only the overlay shows the times
            if (showsEffects && pLogicalDevice->imguiOverlay && pLogicalDevice->imguiOverlay->isVisible())
                pLogicalSwapchain->effectTimer.update(pLogicalDevice, index, pLogicalSwapchain->effectTimes);

            // Submit effect command buffer
            VkSubmitInfo submitInfo = {};
            submitInfo.sType              = VK_STRUCTURE_TYPE_SUBMIT_INFO;
            submitInfo.waitSemaphoreCount = i == 0 ? pPresentInfo->waitSemaphoreCount : 0;
            submitInfo.pWaitSemaphores    = i == 0 ? pPresentInfo->pWaitSemaphores : nullptr;
            submitInfo.pWaitDstStageMask  = i == 0 ? waitStages.data() : nullptr;
            submitInfo.commandBufferCount = commands.commandBuffers.size();
            submitInfo.pCommandBuffers    = commands.commandBuffers.data();
            submitInfo.signalSemaphoreCount = 1;
            submitInfo.pSignalSemaphores    = &pLogicalSwapchain->semaphores[index];

            VkResult vr = submitToQueue(pLogicalDevice, submitInfo, commands.fence);
            if (vr != VK_SUCCESS)
                return vr;

            // Update and render overlay
            updateOverlayState(pLogicalDevice, *pLogicalSwapchain, presentEffect);

            VkSemaphore finalSemaphore;
            vr = submitOverlayFrame(pLogicalDevice, pLogicalSwapchain, index, finalSemaphore);
            if (vr != VK_SUCCESS)
                return vr;

            presentSemaphores.push_back(finalSemaphore);
        }

        VkPresentInfoKHR presentInfo   = *pPresentInfo;
        presentInfo.waitSemaphoreCount = presentSemaphores.size();
        presentInfo.pWaitSemaphores    = presentSemaphores.data();

        l.unlock();
        return presentToNextLayer(pLogicalDevice, queue, &presentInfo);
    }

    template<typename SubmitInfo>
    void recordSubmit(LogicalDevice* pLogicalDevice, VkQueue queue, uint32_t count, const SubmitInfo* pSubmits)
    {
        frameRecorder.submit(count, pSubmits);
        if (pLogicalDevice->hudFinder)
            pLogicalDevice->hudFinder->submit(queue, count, pSubmits);
        if (pLogicalDevice->depthFinder)
            pLogicalDevice->depthFinder->submit(queue, count, pSubmits);
    }

    VKAPI_ATTR VkResult VKAPI_CALL vkBasalt_QueueSubmit(VkQueue queue, uint32_t submitCount, const VkSubmitInfo* pSubmits, VkFence fence)
    {
        LogicalDevice* pLogicalDevice = findDevice(queue);
        auto           lock           = lockQueue(pLogicalDevice, queue);
        recordSubmit(pLogicalDevice, queue, submitCount, pSubmits);
        return pLogicalDevice->vkd.QueueSubmit(queue, submitCount, pSubmits, fence);
    }

    VKAPI_ATTR VkResult VKAPI_CALL vkBasalt_QueueSubmit2(VkQueue queue, uint32_t submitCount, const VkSubmitInfo2* pSubmits, VkFence fence)
    {
        LogicalDevice* pLogicalDevice = findDevice(queue);
        auto           lock           = lockQueue(pLogicalDevice, queue);
        recordSubmit(pLogicalDevice, queue, submitCount, pSubmits);
        return pLogicalDevice->vkd.QueueSubmit2(queue, submitCount, pSubmits, fence);
    }

    VKAPI_ATTR VkResult VKAPI_CALL vkBasalt_QueueSubmit2KHR(VkQueue queue, uint32_t submitCount, const VkSubmitInfo2* pSubmits, VkFence fence)
    {
        LogicalDevice* pLogicalDevice = findDevice(queue);
        auto           lock           = lockQueue(pLogicalDevice, queue);
        recordSubmit(pLogicalDevice, queue, submitCount, pSubmits);
        return pLogicalDevice->vkd.QueueSubmit2KHR(queue, submitCount, pSubmits, fence);
    }

    VKAPI_ATTR VkResult VKAPI_CALL vkBasalt_QueueBindSparse(VkQueue queue, uint32_t bindInfoCount, const VkBindSparseInfo* pBindInfo, VkFence fence)
    {
        LogicalDevice* pLogicalDevice = findDevice(queue);
        auto           lock           = lockQueue(pLogicalDevice, queue);
        return pLogicalDevice->vkd.QueueBindSparse(queue, bindInfoCount, pBindInfo, fence);
    }

    VKAPI_ATTR VkResult VKAPI_CALL vkBasalt_QueueWaitIdle(VkQueue queue)
    {
        LogicalDevice* pLogicalDevice = findDevice(queue);
        auto           lock           = lockQueue(pLogicalDevice, queue);
        return pLogicalDevice->vkd.QueueWaitIdle(queue);
    }

    VKAPI_ATTR VkResult VKAPI_CALL vkBasalt_DeviceWaitIdle(VkDevice device)
    {
        LogicalDevice* pLogicalDevice = findDevice(device);
        auto           lock           = lockQueue(pLogicalDevice, pLogicalDevice->queue);
        return pLogicalDevice->vkd.DeviceWaitIdle(device);
    }

    VKAPI_ATTR void VKAPI_CALL vkBasalt_DestroySwapchainKHR(VkDevice device, VkSwapchainKHR swapchain, const VkAllocationCallbacks* pAllocator)
    {
        if (!swapchain)
            return;

        Logger::trace("vkDestroySwapchainKHR " + convertToString(swapchain));

        // we need to delete the infos of the oldswapchain
        if (LogicalSwapchain* pLogicalSwapchain = findSwapchain(swapchain))
        {
            scoped_lock effects(effectLock);
            pLogicalSwapchain->destroy();

            scoped_lock l(globalLock);
            swapchainMap.erase(swapchain);
        }

        findDevice(device)->vkd.DestroySwapchainKHR(device, swapchain, pAllocator);
    }

    ///////////////////////////////////////////////////////////////////////////////////////////
    // Enumeration function

    VkResult VKAPI_CALL vkBasalt_EnumerateInstanceLayerProperties(uint32_t* pPropertyCount, VkLayerProperties* pProperties)
    {
        if (pPropertyCount)
            *pPropertyCount = 1;

        if (pProperties)
        {
            std::strcpy(pProperties->layerName, VKBASALT_NAME);
            std::strcpy(pProperties->description, "a post processing layer");
            pProperties->implementationVersion = 1;
            pProperties->specVersion           = VK_MAKE_VERSION(1, 2, 0);
        }

        return VK_SUCCESS;
    }

    VkResult VKAPI_CALL vkBasalt_EnumerateDeviceLayerProperties(VkPhysicalDevice   physicalDevice,
                                                                uint32_t*          pPropertyCount,
                                                                VkLayerProperties* pProperties)
    {
        return vkBasalt_EnumerateInstanceLayerProperties(pPropertyCount, pProperties);
    }

    VkResult VKAPI_CALL vkBasalt_EnumerateInstanceExtensionProperties(const char*            pLayerName,
                                                                      uint32_t*              pPropertyCount,
                                                                      VkExtensionProperties* pProperties)
    {
        if (pLayerName == NULL || std::strcmp(pLayerName, VKBASALT_NAME))
        {
            return VK_ERROR_LAYER_NOT_PRESENT;
        }

        // don't expose any extensions
        if (pPropertyCount)
        {
            *pPropertyCount = 0;
        }
        return VK_SUCCESS;
    }

    VkResult VKAPI_CALL vkBasalt_EnumerateDeviceExtensionProperties(VkPhysicalDevice       physicalDevice,
                                                                    const char*            pLayerName,
                                                                    uint32_t*              pPropertyCount,
                                                                    VkExtensionProperties* pProperties)
    {
        // pass through any queries that aren't to us
        if (pLayerName == NULL || std::strcmp(pLayerName, VKBASALT_NAME))
        {
            if (physicalDevice == VK_NULL_HANDLE)
            {
                return VK_SUCCESS;
            }

            PFN_vkEnumerateDeviceExtensionProperties enumerateFunc;
            {
                scoped_lock l(globalLock);
                enumerateFunc = instanceDispatchMap[GetKey(physicalDevice)].EnumerateDeviceExtensionProperties;
            }
            return enumerateFunc(physicalDevice, pLayerName, pPropertyCount, pProperties);
        }

        // don't expose any extensions
        if (pPropertyCount)
        {
            *pPropertyCount = 0;
        }
        return VK_SUCCESS;
    }
} // namespace vkBasalt

extern "C"
{ // these are the entry points for the layer, so they need to be c-linkeable

    VK_BASALT_EXPORT PFN_vkVoidFunction VKAPI_CALL vkBasalt_GetDeviceProcAddr(VkDevice device, const char* pName);
    VK_BASALT_EXPORT PFN_vkVoidFunction VKAPI_CALL vkBasalt_GetInstanceProcAddr(VkInstance instance, const char* pName);

#define GETPROCADDR(func) \
    if (!std::strcmp(pName, "vk" #func)) \
        return vkBasalt::getHook<vkBasalt::vkBasalt_##func>();
    /*
    Return our funktions for the funktions we want to intercept
    the macro takes the name and returns our vkBasalt_##func, if the name is equal
    */

    // vkGetDeviceProcAddr needs to behave like vkGetInstanceProcAddr thanks to some games
#define INTERCEPT_CALLS \
    /* instance chain functions we intercept */ \
    if (!std::strcmp(pName, "vkGetInstanceProcAddr")) \
        return (PFN_vkVoidFunction) &vkBasalt_GetInstanceProcAddr; \
    GETPROCADDR(EnumerateInstanceLayerProperties); \
    GETPROCADDR(EnumerateInstanceExtensionProperties); \
    GETPROCADDR(CreateInstance); \
    GETPROCADDR(DestroyInstance); \
\
    /* device chain functions we intercept*/ \
    if (!std::strcmp(pName, "vkGetDeviceProcAddr")) \
        return (PFN_vkVoidFunction) &vkBasalt_GetDeviceProcAddr; \
    GETPROCADDR(EnumerateDeviceLayerProperties); \
    GETPROCADDR(EnumerateDeviceExtensionProperties); \
    GETPROCADDR(CreateDevice); \
    GETPROCADDR(DestroyDevice); \
    GETPROCADDR(CreateSwapchainKHR); \
    GETPROCADDR(GetSwapchainImagesKHR); \
    GETPROCADDR(QueuePresentKHR); \
    GETPROCADDR(DestroySwapchainKHR);

    // Games check if these are null to see what the device supports, so only return ours if the next layer has them
#define INTERCEPT_SUPPORTED_CALLS \
    GETPROCADDR(QueueSubmit); \
    GETPROCADDR(QueueSubmit2); \
    GETPROCADDR(QueueSubmit2KHR); \
    GETPROCADDR(QueueBindSparse); \
    GETPROCADDR(QueueWaitIdle); \
    GETPROCADDR(DeviceWaitIdle); \
    if (PFN_vkVoidFunction hook = vkBasalt::findFrameRecorderHook(pName)) \
        return hook;

    VK_BASALT_EXPORT PFN_vkVoidFunction VKAPI_CALL vkBasalt_GetDeviceProcAddr(VkDevice device, const char* pName)
    {
        vkBasalt::initConfigs();

        INTERCEPT_CALLS

        if (!device)
            return nullptr;

        vkBasalt::LogicalDevice* pLogicalDevice = vkBasalt::findDevice(device);
        PFN_vkVoidFunction       nextFunc       = pLogicalDevice ? pLogicalDevice->vkd.GetDeviceProcAddr(device, pName) : nullptr;
        if (!nextFunc)
            return nullptr;

        INTERCEPT_SUPPORTED_CALLS

        return nextFunc;
    }

    VK_BASALT_EXPORT PFN_vkVoidFunction VKAPI_CALL vkBasalt_GetInstanceProcAddr(VkInstance instance, const char* pName)
    {
        vkBasalt::initConfigs();

        INTERCEPT_CALLS

        if (!instance)
            return nullptr;

        PFN_vkVoidFunction nextFunc = vkBasalt::getNextInstanceFunc(instance, pName);
        if (!nextFunc)
            return nullptr;

        GETPROCADDR(CreateXcbSurfaceKHR);
        GETPROCADDR(CreateXlibSurfaceKHR);
        GETPROCADDR(CreateWaylandSurfaceKHR);
        GETPROCADDR(DestroySurfaceKHR);
        INTERCEPT_SUPPORTED_CALLS

        return nextFunc;
    }

    // The loader skips the layer if this fails
    static VkResult negotiate(VkNegotiateLayerInterface* pInterface, bool canLoad)
    {
        if (!canLoad || pInterface->loaderLayerInterfaceVersion < 2)
            return VK_ERROR_INITIALIZATION_FAILED;

        pInterface->loaderLayerInterfaceVersion  = 2;
        pInterface->pfnGetInstanceProcAddr       = vkBasalt_GetInstanceProcAddr;
        pInterface->pfnGetDeviceProcAddr         = vkBasalt_GetDeviceProcAddr;
        pInterface->pfnGetPhysicalDeviceProcAddr = nullptr;
        return VK_SUCCESS;
    }

    VK_BASALT_EXPORT VkResult VKAPI_CALL vkBasalt_Negotiate(VkNegotiateLayerInterface* pInterface)
    {
        return negotiate(pInterface, vkBasalt::canLoad());
    }

    VK_BASALT_EXPORT VkResult VKAPI_CALL vkBasalt_NegotiateCompat(VkNegotiateLayerInterface* pInterface)
    {
        return negotiate(pInterface, vkBasalt::canLoadCompat());
    }

} // extern "C"
