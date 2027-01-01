#ifndef IMGUI_OVERLAY_HPP_INCLUDED
#define IMGUI_OVERLAY_HPP_INCLUDED

#include <array>
#include <vector>
#include <memory>
#include <string>
#include <chrono>
#include <map>
#include <optional>
#include <set>
#include <utility>

#include "vulkan_include.hpp"
#include "logical_device.hpp"
#include "clipboard.hpp"
#include "effect_history.hpp"
#include "effect_timer.hpp"
#include "gamepad_navigation.hpp"
#include "window_mover.hpp"
#include "tab_mover.hpp"
#include "screen_keyboard/screen_keyboard.hpp"
#include "highlighted_effects.hpp"
#include "keyboard_input.hpp"
#include "reshade_preset.hpp"
#include "effects/effects_snapshot.hpp"
#include "effects/params/effect_param.hpp"

struct ImGuiContext;

namespace vkBasalt
{
    struct ConfigRequest;
    class Config;
    class Effect;
    class EffectRegistry;

    struct OverlayState
    {
        std::vector<std::string> effectNames;           // Effects in current config
        std::vector<std::string> disabledEffects;       // Effects that are unchecked (in list but not rendered)
        std::vector<std::string> currentConfigEffects;  // ReShade effects from current config (e.g., tunic.conf)
        std::vector<std::string> defaultConfigEffects;  // ReShade effects from default vkBasalt.conf (no duplicates)
        std::map<std::string, std::string> effectPaths; // Effect name -> file path (for reshade effects)
        std::shared_ptr<Config> config;
        std::string configPath;
        std::string configName;  // Just the filename (e.g., "tunic.conf")
        bool effectsEnabled = true;
        std::vector<EffectTime> effectTimes;
        // Parameters now read directly from EffectRegistry
    };

    // UI preferences that persist across swapchain recreation
    // Effect-related state is managed by EffectRegistry
    // Settings are managed by SettingsManager
    struct OverlayPersistentState
    {
        bool visible = false;
    };

    class ImGuiOverlay
    {
    public:
        ImGuiOverlay(LogicalDevice* device, VkFormat swapchainFormat, OverlayPersistentState* persistentState);
        ~ImGuiOverlay();

        void toggle();
        bool isRecordingGamepadShortcut() const { return visible && listeningForGamepad; }
        void ignoreHeldGamepadButtons() { gamepadNavigation.ignoreUntilReleased(); }
        bool isVisible() const { return visible; }

        void updateState(OverlayState newState);

        // Returns modified parameters when Apply is clicked, empty otherwise
        std::vector<std::unique_ptr<EffectParam>> getModifiedParams();
        bool hasModifiedParams() const { return applyRequested; }
        void clearApplyRequest() { applyRequested = false; }

        // Config switching
        bool hasPendingConfig() const { return pendingConfig != nullptr; }
        std::shared_ptr<Config> takePendingConfig() { return std::exchange(pendingConfig, nullptr); }

        // Undo and redo
        bool hasPendingSnapshot() const { return pendingSnapshot.has_value(); }
        EffectsSnapshot takePendingSnapshot() { return *std::exchange(pendingSnapshot, std::nullopt); }
        // The effects changed without a click or a key
        void checkEffectHistory();

        // Effects toggle (global on/off)
        bool hasToggleEffectsRequest() const { return toggleEffectsRequested; }
        void clearToggleEffectsRequest() { toggleEffectsRequested = false; }

        // Set the effect registry (single source of truth for enabled states)
        void setEffectRegistry(EffectRegistry* registry) { pEffectRegistry = registry; }

        // Trigger debounced reload (for config switch)
        void markDirty() { paramsDirty = true; lastChangeTime = std::chrono::steady_clock::now(); }

        // Show the game without its HUD (debug window)
        bool showsWithoutHud() const { return showWithoutHud; }

        // Settings were saved (keybindings need reload)
        bool hasSettingsSaved() const { return settingsSaved; }
        void clearSettingsSaved() { settingsSaved = false; }

        // Shader paths were changed (effect list needs refresh)
        bool hasShaderPathsChanged() const { return shaderPathsChanged; }
        void clearShaderPathsChanged() { shaderPathsChanged = false; }

        // Returns all selected effects (enabled + disabled, for parameter collection)
        const std::vector<std::string>& getSelectedEffects() const;

        // Set effects list (when loading a different config)
        // disabledEffects: effects that should be unchecked (in list but not rendered)
        void setSelectedEffects(const std::vector<std::string>& effects,
                                const std::vector<std::string>& disabledEffects = {});

        VkCommandBuffer recordFrame(VkImageView imageView, VkFormat format, uint32_t width, uint32_t height, const GameWindow& gameWindow);

        // Submits the command buffer returned by the last recordFrame call
        VkResult submitFrame(const VkSubmitInfo& submitInfo);

    private:
        // ImGui's ImageCount must match this: waiting for a frame's fence is what makes its vertex buffers safe to reuse
        static constexpr uint32_t FRAMES_IN_FLIGHT = 3;

        struct FrameData
        {
            VkCommandBuffer commandBuffer = VK_NULL_HANDLE;
            VkFence fence = VK_NULL_HANDLE;
            VkFramebuffer framebuffer = VK_NULL_HANDLE;
            bool submitted = false;
        };

        void initVulkanBackend(VkFormat swapchainFormat);
        void createRenderPass(VkFormat format);
        void updateSwapchainFormat(VkFormat format);
        void makeCurrent();
        bool waitForFrame(FrameData& frame);
        void setInputActive(bool active);
        void saveToPersistentState();
        void saveLayout();
        void saveCurrentConfig();
        void renderSaveResult();
        void loadConfig(const std::string& name);
        void switchToConfig(std::shared_ptr<Config> config, const std::string& name);
        void renameConfig(const std::string& name, const std::string& newName);
        void deleteConfig(const std::string& name);
        void importPreset(const std::string& path);
        void updateShaderDownloads();
        void updateClipboard(const GameWindow& gameWindow, bool isPasteKeyPressed);
        void renderPastedPresetPopup();
        void importPastedPreset();
        void renderPatchNotesPopup();

        // View rendering methods (implemented in separate files)
        void renderAddEffectsView();
        void openConfigsDialog();
        void renderConfigsDialog();
        void renderConfigList(const std::vector<std::string>& names);
        void renderImportButton();
        void handleConfigRequest(const std::string& name, const ConfigRequest& request);
        void renderSettingsView(const KeyboardState& keyboard);
        void renderGamepadShortcut();  // Part of settings view
        void recordGamepadShortcut();
        void setGamepadShortcut(GamepadButtons buttons);
        void renderShaderManagerView();
        void renderShaderTestSection();  // Shader test UI (part of shader manager)
        void showMainView();
        void renderMainView(const KeyboardState& keyboard);
        void renderImportNotes();  // Part of main view
        void renderMissingEffect(const std::string& effectName);
        void renderEffectMenu(size_t row);
        void updateGamepadOnEffect(size_t row);
        void renderEffectsHelp();
        void updateHighlightedEffects(size_t row);
        void setEffectsEnabled(const std::vector<std::string>& effectNames, bool isEnabled);
        void resetEffects(const std::vector<std::string>& effectNames);
        void removeEffects(const std::set<size_t>& rows);
        void moveEffects(const std::set<size_t>& rows, size_t position);
        void copyEffects(const std::set<size_t>& rows);
        void pasteEffects(size_t position);
        bool insertCopiedEffects(const std::string& text, std::optional<size_t> wantedPosition);
        void renderEffectListMenu();
        void updateEffectHistory(const KeyboardState& keyboard);
        void renderHudMaskOption();
        void renderHudDetectionPopup();
        void renderHudDetectionWarning();
        void setHudMasked(bool isMasked);
        void saveSettings();
        void renderDiagnosticsView();
        void renderEffectTimes();
        void renderDebugWindow();  // Debug window with effect registry and log data
        void renderFrameListTab();  // What the game drew in a recorded frame (part of debug window)
        void renderHudFinder();  // Part of frame list tab

        LogicalDevice* pLogicalDevice;
        OverlayPersistentState* pPersistentState;
        EffectRegistry* pEffectRegistry = nullptr;  // Single source of truth for enabled states
        VkDescriptorPool descriptorPool = VK_NULL_HANDLE;
        VkRenderPass renderPass = VK_NULL_HANDLE;
        VkCommandPool commandPool = VK_NULL_HANDLE;
        std::array<FrameData, FRAMES_IN_FLIGHT> frames;
        uint32_t frameIndex = 0;
        std::chrono::steady_clock::time_point lastFrameTime;
        float secondsPerFrame = 0.0f;  // The last one
        VkFormat swapchainFormat = VK_FORMAT_UNDEFINED;
        ImGuiContext* imguiContext = nullptr;
        OverlayState state;
        std::vector<std::pair<std::string, std::string>> pendingAddEffects;  // {instanceName, effectType} to add
        bool inSelectionMode = false;
        int insertPosition = -1;  // Position to insert effects (-1 = append to end)
        char addEffectsSearch[64] = "";  // Search filter for add effects view
        bool inConfigsDialog = false;
        int currentTab = 0;  // 0=Effects, 1=Shaders, 2=Settings, 3=Diagnostics

        // Shader Manager state
        std::vector<std::string> shaderMgrParentDirs;
        std::vector<std::string> shaderMgrShaderPaths;
        std::vector<std::string> shaderMgrTexturePaths;
        bool shaderMgrInitialized = false;

        // Shader test state
        bool shaderTestRunning = false;
        bool shaderTestComplete = false;
        size_t shaderTestCurrentIndex = 0;
        int shaderTestDuplicateCount = 0;  // Number of duplicate shaders skipped
        std::vector<std::pair<std::string, std::string>> shaderTestQueue;  // {effectName, filePath}
        std::vector<std::tuple<std::string, std::string, bool, std::string>> shaderTestResults;  // {name, path, success, error}

        // UI state for settings view
        int listeningForKey = 0;  // 0=none, 1=toggle, 2=reload, 3=overlay
        bool listeningForGamepad = false;
        GamepadButtons recordedButtons = 0;
        GamepadState gamepad;  // In this frame
        GamepadNavigation gamepadNavigation;
        WindowMover windowMover;
        TabMover tabMover;
        ScreenKeyboard screenKeyboard;
        bool settingsSaved = false;  // True when settings saved, cleared by basalt.cpp
        bool shaderPathsChanged = false;  // True when shader manager saved, cleared by basalt.cpp

        // UI state for debug window
        int debugWindowTab = 0;  // 0=Registry, 1=Log, 2=Frame
        bool frameListOnlyScreenSized = true;
        bool showWithoutHud = false;
        bool debugLogFilters[5] = {true, true, true, true, true};  // Trace, Debug, Info, Warn, Error
        char debugLogSearch[128] = "";  // Search filter for log tab
        HighlightedEffects highlightedEffects;
        int dragSourceIndex = -1;   // Index of effect being dragged, -1 if none
        std::optional<size_t> dropPosition;  // Dragged effects go before this index, or to the end
        bool isDragging = false;    // True while actively dragging
        bool applyRequested = false;
        bool toggleEffectsRequested = false;
        bool paramsDirty = false;  // True when params changed, waiting for debounce
        std::chrono::steady_clock::time_point lastChangeTime;
        bool visible = false;
        bool initialized = false;
        bool backendInitialized = false;
        bool dockLayoutInitialized = false;  // True after default dock layout is set up
        char saveConfigName[256] = "";
        std::string configError;
        std::string configToFocus;  // In the list of the next frame
        std::vector<std::string> importNotes;
        Clipboard clipboard;
        bool pasteRequested = false;
        std::optional<size_t> pastePosition;  // In the list of effects, if the user pasted there
        std::string textToCopy;
        bool patchNotesRequested = false;
        ReshadePreset pastedPreset;
        bool saveFailed = false;     // Until the next time it's saved
        double showSavedUntil = 0.0; // In ImGui's time
        std::shared_ptr<Config> pendingConfig;
        EffectHistory effectHistory;
        std::optional<EffectsSnapshot> pendingSnapshot;  // The user went back to this one
        int historyChecks = 1;           // In how many frames to look for changes. The first one remembers how it was before them
        bool lastClickMadeStep = false;
        bool undoRequested = false;
        bool redoRequested = false;
    };

} // namespace vkBasalt

#endif // IMGUI_OVERLAY_HPP_INCLUDED
