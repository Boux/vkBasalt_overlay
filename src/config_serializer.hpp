#ifndef CONFIG_SERIALIZER_HPP_INCLUDED
#define CONFIG_SERIALIZER_HPP_INCLUDED

#include <iosfwd>
#include <string>
#include <vector>
#include <map>

#include "effects/effect_config.hpp"

namespace vkBasalt
{
    // Serialized parameter format for config files
    struct ConfigParam
    {
        std::string effectName;
        std::string paramName;
        std::string value;
    };

    // The effects of a config file with everything that belongs to them
    struct ConfigEffects
    {
        std::vector<std::string>            effects;          // Enabled and disabled
        std::vector<std::string>            disabledEffects;  // Unchecked, they aren't rendered
        std::vector<ConfigParam>            params;
        std::map<std::string, std::string>  paths;            // Effect name -> shader file, or type of a built-in effect
        std::vector<PreprocessorDefinition> preprocessorDefs;
    };

    // Global vkBasalt settings (from vkBasalt.conf)
    struct VkBasaltSettings
    {
        bool overlayBlockInput = false;
        bool overlayBlockGamepad = true;
        std::string toggleKey = "Home";
        std::string reloadKey = "F10";
        std::string overlayKey = "End";
        std::string overlayGamepadButtons = "L2+R2+L3+R3";  // Held together
        bool enableOnLaunch = true;
        bool depthCapture = false;
        bool hudDetection = false;  // Follow what the game draws, needed to keep effects off the HUD
        bool autoApply = true;  // Auto-apply changes without clicking Apply
        int autoApplyDelay = 200;  // ms delay before auto-applying changes
        bool showDebugWindow = false;  // Show debug window with raw effect registry data
        bool frameRecording = false;  // Let the debug window list what the game draws
        std::string seenPatchNotes;  // The version of the last patch notes that the user closed
    };

    // Shader Manager configuration (from shader_manager.conf)
    struct ShaderManagerConfig
    {
        std::vector<std::string> parentDirectories;       // User-added parent dirs to scan
        std::vector<std::string> discoveredShaderPaths;   // Auto-discovered Shaders/ dirs
        std::vector<std::string> discoveredTexturePaths;  // Auto-discovered Textures/ dirs
    };

    class ConfigSerializer
    {
    public:
        // Save a game-specific config to ~/.config/vkBasalt-overlay/configs/<name>.conf
        // maskHud: keep the effects off the game's HUD
        // effectsBehindHud: show the effects behind the see-through parts of the HUD
        // adjustToColorCorrection: the game can change the colors of the whole image after the HUD
        static bool saveConfig(const std::string& configName, const ConfigEffects& effects, bool maskHud, bool effectsBehindHud, bool adjustToColorCorrection);

        // The same lines, without a file
        static void writeConfig(std::ostream& file, const ConfigEffects& effects, bool maskHud, bool effectsBehindHud, bool adjustToColorCorrection);

        // Only the lines of the effects
        static void writeEffects(std::ostream& file, const ConfigEffects& effects);

        // Get the base config directory path (~/.config/vkBasalt-overlay/)
        static std::string getBaseConfigDir();

        // Get the configs directory path (~/.config/vkBasalt-overlay/configs/)
        static std::string getConfigsDir();

        static std::string getConfigPath(const std::string& configName);

        // List available config files
        static std::vector<std::string> listConfigs();

        // Delete a config file. It isn't a default anymore then
        static bool deleteConfig(const std::string& configName);

        // Fails if there's already a config with the new name. The defaults follow
        static bool renameConfig(const std::string& configName, const std::string& newName);

        // The config that's loaded at the start, empty if there's none. Without a game, it's the one for all games
        static bool setDefaultConfig(const std::string& configName, const std::string& gameId = "");
        static std::string getDefaultConfig(const std::string& gameId = "");

        // Global settings management (vkBasalt.conf)
        static VkBasaltSettings loadSettings();
        static bool saveSettings(const VkBasaltSettings& settings);

        // Shader Manager config (shader_manager.conf)
        static ShaderManagerConfig loadShaderManagerConfig();
        static bool saveShaderManagerConfig(const ShaderManagerConfig& config);

        // Ensure vkBasalt.conf exists with defaults (call early at startup)
        static void ensureConfigExists();

    private:
        static std::string getDefaultConfigPath(const std::string& gameId);
        static std::string getGameDefaultsDir();

        // In the defaults of all games
        static void replaceDefaultConfig(const std::string& configName, const std::string& newName);
    };

} // namespace vkBasalt

#endif // CONFIG_SERIALIZER_HPP_INCLUDED
