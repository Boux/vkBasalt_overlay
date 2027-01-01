#ifndef SETTINGS_MANAGER_HPP_INCLUDED
#define SETTINGS_MANAGER_HPP_INCLUDED

#include <string>

#include "config_serializer.hpp"

namespace vkBasalt
{
    // Single source of truth for all vkBasalt settings.
    // Similar to EffectRegistry for effect parameters.
    //
    // Usage:
    // - Call initialize() once at startup to load from config
    // - Read/write settings directly via getters/setters
    // - Call save() to persist changes to vkBasalt.conf
    class SettingsManager
    {
    public:
        // Initialize from vkBasalt.conf (call once at startup)
        void initialize();

        // Check if already initialized
        bool isInitialized() const { return initialized; }

        // Save current settings to vkBasalt.conf
        bool save();

        // Getters
        bool getOverlayBlockInput() const { return settings.overlayBlockInput; }
        bool getOverlayBlockGamepad() const { return settings.overlayBlockGamepad; }
        const std::string& getToggleKey() const { return settings.toggleKey; }
        const std::string& getReloadKey() const { return settings.reloadKey; }
        const std::string& getOverlayKey() const { return settings.overlayKey; }
        const std::string& getOverlayGamepadButtons() const { return settings.overlayGamepadButtons; }
        bool getEnableOnLaunch() const { return settings.enableOnLaunch; }
        bool getDepthCapture() const { return settings.depthCapture; }
        bool getHudDetection() const { return settings.hudDetection; }
        bool getAutoApply() const { return settings.autoApply; }
        int getAutoApplyDelay() const { return settings.autoApplyDelay; }
        bool getShowDebugWindow() const { return settings.showDebugWindow; }
        bool getFrameRecording() const { return settings.frameRecording; }
        const std::string& getSeenPatchNotes() const { return settings.seenPatchNotes; }
        bool needsFrameRecorder() const { return settings.hudDetection || settings.frameRecording || settings.depthCapture; }

        // Setters (update in-memory state, call save() to persist)
        void setOverlayBlockInput(bool value) { settings.overlayBlockInput = value; }
        void setOverlayBlockGamepad(bool value) { settings.overlayBlockGamepad = value; }
        void setToggleKey(const std::string& value) { settings.toggleKey = value; }
        void setReloadKey(const std::string& value) { settings.reloadKey = value; }
        void setOverlayKey(const std::string& value) { settings.overlayKey = value; }
        void setOverlayGamepadButtons(const std::string& value) { settings.overlayGamepadButtons = value; }
        void setEnableOnLaunch(bool value) { settings.enableOnLaunch = value; }
        void setDepthCapture(bool value) { settings.depthCapture = value; }
        void setHudDetection(bool value) { settings.hudDetection = value; }
        void setAutoApply(bool value) { settings.autoApply = value; }
        void setAutoApplyDelay(int value) { settings.autoApplyDelay = value; }
        void setShowDebugWindow(bool value) { settings.showDebugWindow = value; }
        void setFrameRecording(bool value) { settings.frameRecording = value; }
        void setSeenPatchNotes(const std::string& value) { settings.seenPatchNotes = value; }

        // Get raw settings struct (for bulk operations)
        const VkBasaltSettings& getSettings() const { return settings; }

    private:
        VkBasaltSettings settings;
        bool initialized = false;
    };

    // Global settings manager instance (like effectRegistry)
    extern SettingsManager& settingsManager;

} // namespace vkBasalt

#endif // SETTINGS_MANAGER_HPP_INCLUDED
