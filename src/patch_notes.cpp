#include "patch_notes.hpp"

#include <algorithm>

namespace vkBasalt
{
    namespace
    {
        constexpr const char* CHANGES_0_6_2[] = {
            "The overlay works with a gamepad: hold L2+R2+L3+R3 to open it, or pick other buttons in the Settings tab. The game doesn't react to the gamepad until you close the overlay",
            "On-screen keyboard for the gamepad: press A on a text field, or Y on a slider to type a number",
            "New file browser with common and recent folders, and a search. Press Ctrl+V in it to go to a copied path",
            "Each game can have its own default config: click \"...\" next to Save, then right-click a config",
            "Saved configs can be renamed in the same menu",
            "Fixed: the Diagnostics tab showed far too many FPS since 0.6.1",
        };

        constexpr const char* CHANGES_0_6_1[] = {
            "The options of ReShade shaders are in groups that you can open and close, if the shader has them",
            "Colors have a color picker: click the square next to the numbers",
            "Help texts of ReShade shaders are shown above their options",
            "Fixed: some options with named choices were sliders, like in naturalCRT",
            "Fixed: some numbers couldn't be set high enough, like the display size of RetroTV",
            "Fixed: at high frame rates, double-clicking a slider to reset it only worked with very fast clicks",
            "Fixed: some ReShade shaders stopped working or looked wrong after other shaders were downloaded, like Swirl and MagicBloom",
        };

        constexpr const char* CHANGES_0_6_0[] = {
            "ReShade shaders that use compute shaders work, like iMMERSE MXAO and SMAA",
            "ReShade shaders with 1D and 3D textures work, like iMMERSE FILMGRAIN and CubeLUT3D",
            "Select several effects with Ctrl or Shift and a click, then drag them, or right-click to remove, reset, enable or disable them",
            "Copy effects with Ctrl+C and paste them into another config with Ctrl+V, or use the right-click menu",
            "Undo changes in the Effects tab with Ctrl+Z, also after switching to another config. Redo with Ctrl+Shift+Z or Ctrl+Y",
            "Pasting a ReShade preset doesn't ask for a name anymore. To keep the effects, type a name at the top and click Save",
            "Some ReShade shaders are faster, like Gravity: parts that only have to run once don't run in every frame anymore",
            "Fixed: some ReShade shaders made the screen black while they had nothing to draw",
            "Fixed: \"Reset to Defaults\" didn't reset the preprocessor values of an effect",
            "Fixed: moving or removing an effect could open or close another one in the list",
        };

        constexpr const char* CHANGES_0_5_1[] = {
            "\"Keep effects off the HUD\" works in more games that use Vulkan themselves, without DXVK",
            "Fixed: with \"Keep effects off the HUD\", parts of some menus still had effects, like in Deep Rock Galactic",
            "Fixed: \"Keep effects off the HUD\" didn't find the HUD in some Unreal Engine games, like VHOLUME",
            "Fixed: with \"Keep effects off the HUD\", all effects could disappear when you looked at certain places, because the game's "
            "shadows were mistaken for the HUD",
            "Fixed: ReShade shaders that only change parts of the screen could show an old picture in the other parts",
            "Fixed: ReShade shaders that leave trails, like FakeMotionBlur, had trails that were too short",
        };

        constexpr const char* CHANGES_0_5_0[] = {
            "Many more ReShade shaders work: the shader compiler is now the one from ReShade 6.9.1",
            "Fixed: shaders made for Windows didn't find some of their files, because Windows ignores upper and lower case in paths",
            "Fixed: some ReShade shaders had wrong colors or were black",
        };

        constexpr const char* CHANGES_0_4_1[] = {
            "\"Keep effects off the HUD\" costs less performance",
            "The sharpening effects CAS and DLS are faster",
            "Less CPU time per frame on X11",
        };

        constexpr const char* CHANGES_0_4_0[] = {
            "Import ReShade presets: choose a file, or copy the preset and press Ctrl+V in the overlay",
            "Added support for ReShade configs that have multiple effects in one shader file",
            "Depth Capture is rewritten: effects that use depth, like depth of field, work in more games",
            "The Diagnostics tab shows the GPU time of each effect",
            "Right-click a slider to type a number, or hold Shift while dragging for small changes",
            "Fixed: with \"Keep effects off the HUD\", the HUD flickered when a game was slow",
            "Fixed: effects that were turned off still made the game slower",
            "Fixed: some newer ReShade shaders didn't load",
        };

        constexpr const char* CHANGES_0_3_2[] = {
            "\"Keep effects off the HUD\" works in games that change their colors after drawing the HUD. If effects are missing or the HUD looks "
            "wrong, turn off \"Adjust to the game's color correction\"",
            "32-bit games: there's a 32-bit package for Arch, lib32-vkbasalt-overlay-git",
        };

        constexpr const char* CHANGES_0_3_1[] = {
            "\"Keep effects off the HUD\" needs HUD Detection in the Settings tab. Turn it on and restart the game once, then you can switch the HUD "
            "option at any time",
            "Fixed: some settings threw away effect changes that weren't saved yet",
        };

        constexpr const char* CHANGES_0_3_0[] = {
            "New launch option: use ENABLE_VKBASALT_OVERLAY=1 instead of ENABLE_VKBASALT=1. With GE-Proton, the old one also turns on the original "
            "vkBasalt",
            "Keep effects off the HUD (experimental): menus, health bars and texts stay as the game drew them",
            "Fixed: crashes while a game closes",
        };

        constexpr const char* CHANGES_0_2_0[] = {
            "The overlay works in native Wayland games and with PROTON_ENABLE_WAYLAND=1",
            "Works together with lsfg-vk. The README has the launch options",
            "No limit for the number of effects, and many effects need a lot less VRAM",
            "Blocking game input while the overlay is open is rewritten. Turn it on in the Settings tab",
            "Fixed: crashes and a broken overlay in some games",
            "Fixed: some ReShade effects flickered",
            "Fixed: one effect that failed to load turned off all the others",
            "Fixed: some settings weren't saved or applied correctly",
        };

        constexpr PatchNotes PATCH_NOTES[] = {
            {"0.6.2", CHANGES_0_6_2},
            {"0.6.1", CHANGES_0_6_1},
            {"0.6.0", CHANGES_0_6_0},
            {"0.5.1", CHANGES_0_5_1},
            {"0.5.0", CHANGES_0_5_0},
            {"0.4.1", CHANGES_0_4_1},
            {"0.4.0", CHANGES_0_4_0},
            {"0.3.2", CHANGES_0_3_2},
            {"0.3.1", CHANGES_0_3_1},
            {"0.3.0", CHANGES_0_3_0},
            {"0.2.0", CHANGES_0_2_0},
        };
    } // anonymous namespace

    std::span<const PatchNotes> getPatchNotes()
    {
        return PATCH_NOTES;
    }

    bool hasNewPatchNotes(const std::string& seenVersion)
    {
        if (seenVersion.empty())
            return true;

        // After going back to an older version, the seen one isn't in the list
        return std::ranges::any_of(std::span(PATCH_NOTES).subspan(1), [&](const PatchNotes& notes) { return notes.version == seenVersion; });
    }
} // namespace vkBasalt
