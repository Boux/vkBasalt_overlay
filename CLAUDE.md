# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Build Commands

```bash
# Setup build directory (debug)
meson setup --buildtype=debug builddir

# Setup build directory (release)
meson setup --buildtype=release --prefix=/usr builddir

# Build
ninja -C builddir

# Install
ninja -C builddir install

# 32-bit build
ASFLAGS=--32 CFLAGS=-m32 CXXFLAGS=-m32 PKG_CONFIG_PATH=/usr/lib32/pkgconfig \
meson setup --prefix=/usr --buildtype=release --libdir=lib32 -Dwith_json=false builddir.32
ninja -C builddir.32
```

**Dependencies**: GCC >= 11, X11 development files, wayland-client, wayland-protocols, xkbcommon, glslang, SPIR-V Headers, Vulkan Headers

## Testing

Run any Vulkan game/application with:
```bash
ENABLE_VKBASALT_OVERLAY=1 VKBASALT_LOG_LEVEL=debug ./game
```

Use `VKBASALT_CONFIG_FILE=/path/to/config.conf` to test specific configurations.

After a change, compare the pictures with the last version (see `tests/README.md`):
```bash
tests/compare.py                # the working tree against develop
tests/compare.py --only depth   # only some cases
tests/compare.py --speed        # which version is faster
```

- Everything has to be the same, except what you wanted to change. Say which cases are different and why
- A fix or feature that you can see gets a case in `tests/cases.py`. Break the code on purpose to check that the case notices it
- `tests/` is its own Meson project, so it's never part of a normal build or package

## CRITICAL: EffectRegistry is the Single Source of Truth

**THIS IS THE MOST IMPORTANT ARCHITECTURAL CONCEPT IN THE CODEBASE.**

`EffectRegistry` (`src/effects/effect_registry.hpp`) is the **ONLY** authoritative source for effect parameter values at runtime. All components read from and write to the registry.

### Data Flow (MUST follow this pattern)

```
Config file ──(parsed ONCE at startup)──► EffectRegistry ◄──► UI (reads/writes)
                                               │
                                               ▼
                                    Effects read from Registry
                                               │
                                               ▼
                                           Rendering
```

### Rules (NEVER violate these)

1. **Config is parsed ONCE** - At startup, config values populate EffectRegistry. After that, Config is NOT the source of truth.

2. **UI reads/writes EffectRegistry directly** - The overlay modifies `EffectRegistry` parameters in-place. No intermediate copies.

3. **Effects read from EffectRegistry** - When effects are created/recreated, they get parameter values from `EffectRegistry->getParameter()`, NOT from `pConfig`.

4. **Never sync Registry → pConfig for rendering** - The old pattern of syncing Registry to Config overrides is WRONG. Effects read directly from Registry.

5. **Save writes Registry → file** - When saving config, serialize values FROM EffectRegistry to the config file.

### For ReShade Effects

ReShade effects use specialization constants. The `ReshadeEffect` constructor takes `EffectRegistry*` and reads spec constant values like this:

```cpp
EffectParam* param = pEffectRegistry->getParameter(effectName, paramName);
if (auto* fp = dynamic_cast<FloatParam*>(param))
    value = fp->value;  // Read directly from registry
```

For vector types (float2/3/4, int2/3/4, uint2/3/4), components share the same parameter name but use an index:
```cpp
if (auto* fvp = dynamic_cast<FloatVecParam*>(param))
    value = fvp->value[vectorComponentIndex];  // 0, 1, 2, or 3
```

## Architecture Overview

vkBasalt is a **Vulkan implicit layer** that intercepts Vulkan API calls to apply post-processing effects to game graphics.

### Layer System (basalt.cpp)

The layer intercepts these key Vulkan functions:
- `vkCreateInstance` / `vkDestroyInstance` - Layer initialization
- `vkCreateDevice` / `vkDestroyDevice` - LogicalDevice setup
- `vkCreateSwapchainKHR` / `vkDestroySwapchainKHR` - Create intermediate images for effect processing
- `vkQueuePresentKHR` - **Main entry point**: applies effects before presentation
- `vkGetSwapchainImagesKHR` - Returns wrapped images

**Dispatch tables** (`vkdispatch.hpp`): Store Vulkan function pointers per-instance and per-device. Functions are listed via macros in `vkfuncs.hpp`.

**Global maps** track state by handle:
- `instanceDispatchMap`, `deviceMap` - Dispatch tables
- `swapchainMap` - Per-swapchain effect state (LogicalSwapchain)
- `effectRegistry` - Global registry for effect configurations and parameters

### Effect Processing Flow

```
Original Swapchain Image
    → Effect 1 (CAS, FXAA, etc.)
    → Effect 2
    → ...
    → Final image presented
```

Effects read from one image and write to another. "Fake images" are created in `vkGetSwapchainImagesKHR`: one per swapchain image for the game to render to, plus two that the effects take turns with (`getEffectInputImages`).

### Effect System

**Base class** (`effect.hpp`):
```cpp
class Effect {
    virtual void applyEffect(uint32_t imageIndex, VkCommandBuffer commandBuffer) = 0;
    virtual void updateEffect() {}
};
```

**Built-in effects** (inherit from `SimpleEffect`):
- `effect_cas.cpp` - Contrast Adaptive Sharpening
- `effect_dls.cpp` - Denoised Luma Sharpening
- `effect_fxaa.cpp` - Fast Approximate Anti-Aliasing
- `effect_smaa.cpp` - Subpixel Morphological AA (multi-pass)
- `effect_deband.cpp` - Color banding reduction
- `effect_lut.cpp` - 3D color lookup table

**ReShade FX support** (`effect_reshade.cpp`): Compiles .fx shader files using the embedded ReShade compiler (`src/reshade/`). Takes `EffectRegistry*` to read parameter values.

A shader file can have several techniques. `ReshadeEffect::getPasses` puts the passes of the ones that run in one list. Files with more than one get a `TechniquesParam` (`effect.technique = A:B` in the config). By default, the first technique that draws to the screen runs, and the ones before it, because it can need them. Like in ReShade, techniques with the annotation `enabled` also run when the config doesn't have them, unless all are off (`none`): presets leave them out. An effect without a technique that draws to the screen isn't created (`EffectRegistry::drawsToScreen`).

`GraphicsPass` (`src/effects/passes/`) has the render pass, framebuffers and pipeline of one pass, and `ComputePass` runs a compute shader. `ReshadeEffect` makes the textures and descriptor sets, and decides which image each pass draws to. Like in ReShade, new textures are filled with zeros (`clearNewImages`), because some shaders read them before they write to them.

Compute shaders write to storages (descriptor set 2). Textures that have one (`storageTextures`) always stay in `VK_IMAGE_LAYOUT_GENERAL`, because changing the layout around each pass would cost another wait. Like in ReShade, sRGB doesn't work for them, and compute shaders can't write to the screen.

ReShade draws passes on the screen straight onto the picture. Ours draw to another image, because the pass can read the picture at the same time. Pixels that a pass leaves alone would show what was in that image before, so `applyEffect` copies the picture there first. That costs time, so it only does it for passes that `canSkipPixels` finds: those with blending, a write mask, a stencil test, a reachable `discard` (`canDiscard`), a vertex shader with a condition (`hasCondition`, some move their triangle away with one) or another shape than one triangle.

### Parameter System

**EffectParam** hierarchy (`src/effects/params/effect_param.hpp`):

| Type | Description | Storage |
|------|-------------|---------|
| `FloatParam` | Scalar float | `float value` |
| `FloatVecParam` | float2/3/4 vector | `float value[4]` + `componentCount` |
| `IntParam` | Scalar signed int | `int value` |
| `IntVecParam` | int2/3/4 vector | `int value[4]` + `componentCount` |
| `UintParam` | Scalar unsigned int | `uint32_t value` |
| `UintVecParam` | uint2/3/4 vector | `uint32_t value[4]` + `componentCount` |
| `BoolParam` | Boolean | `bool value` |
| `StringParam` | Text, a file path (`fileTypes`) or one of `items` | `std::string value` |
| `TechniquesParam` | Which techniques of a shader file run, in this order | `std::vector<std::string> value` |

**Vector types use `componentCount`**: Instead of separate Float2Param/Float3Param/Float4Param classes, a single `FloatVecParam` class uses a `componentCount` field (2, 3, or 4) to track the vector size. Same pattern for IntVecParam and UintVecParam.

**Serialization format**: Vector parameters serialize to array-style keys: `ParamName[0]`, `ParamName[1]`, etc.

**Field editors** (`src/overlay/params/fields/`): Each param type has a corresponding field editor that renders the ImGui controls. Registered via `REGISTER_FIELD_EDITOR(ParamType, EditorClass)` macro. All number types share `renderNumberField` (`number_field.cpp`): slider, typing after a right click, small steps with Shift. Numbers without a range in the shader (`readRange` in `reshade_parser.cpp`) have the lowest and highest value of their type as limits, and a field to drag without an end instead of a slider (`renderDrag`). A typed number only reaches the parameter when typing is finished, because auto-apply would load half-typed ones.

`renderParamList` (`src/overlay/params/param_list.cpp`) draws all options of an effect like ReShade does: groups (`ui_category`), help texts (`ui_text`) and no hidden ones. `addDescription` in `reshade_parser.cpp` reads these annotations. Options without a default value aren't specialization constants, most of them only exist for their help text. To keep the order of the shader, `parseReshadeEffect` compiles with `OptionStorage::UNIFORMS`. That code is never used for rendering.

Parameters are stored in `EffectConfig` within `EffectRegistry`. The UI renders these directly and modifies them in-place.

### Shaders

GLSL shaders in `src/shader/` are compiled to SPIR-V by glslangValidator at build time, then embedded as C headers.

To add a new shader:
1. Create `src/shader/myshader.frag.glsl`
2. Add to `src/shader/meson.build`
3. Include generated header in your effect

### Configuration

Config files are parsed at startup to populate EffectRegistry. After initialization, the registry is the source of truth.

`vkBasalt.conf` has the settings. The effects come from a config in `configs/`. `findCurrentConfig` in `basalt.cpp` decides which one is loaded at the start:
1. `$VKBASALT_CONFIG_FILE`
2. The default for this game (`game_defaults/<game ID>`)
3. The default for all games (`default_config`)
4. `vkBasalt.conf` itself

`running_game.cpp` recognizes the game: by its Steam ID, otherwise by the name of its program. Steam's shortcuts to other programs don't have a real ID, and all games of a launcher would share it, so those go by the program too. Changing these IDs would make users lose their defaults.

### ReShade Presets and Shader Packages

- `reshade_preset.cpp` turns a preset into a config file, and the overlay loads that like any other config. It works without the shaders: the values are copied as text
- A preset comes from a file (`importReshadePreset`) or from the clipboard (`view_pasted_preset.cpp`), which first shows its effects. A pasted one is a `Config` without a file (`makeUnsavedConfig`) until the user saves it, so its path is empty
- An effect without its shader has no parameters in `EffectRegistry`. Its values only exist in the config file, so saving takes them from there (`Config::getEffectLines`)
- `shader_folders.cpp` is the only code that searches the shader folders. If several folders have a file with the same name, the first one wins, so keep their order. Only the includes and textures of a shader have their own order (`sortForShader`): its own package, the `Shaders` or `Textures` folders of the others, then their subfolders
- `src/shader_packages/` downloads packages of ReShade's installer (`EffectPackages.ini`). `ShaderDownloader::update` runs every frame while the overlay is open and never waits. Downloads only start with a click
- `curl` runs as its own process. Don't link a TLS library: the layer is loaded into every game, next to the game's own copy
- Zip files come from the internet: `installShaderPackage` only unpacks shaders and textures, never outside of the package's folder, and never replaces a file
- `src/reshade/` is ReShade's compiler from December 2026 (6.9.1, commit `5d48777a`). We changed four things in it, marked with `vkBasalt:`: include paths with backslashes work, includes that weren't found are searched again (`findIncludedFile` in `shader_folders.cpp`), the bindings in the code aren't replaced for each pass, and storages that are passed to a function don't have a format (`remove_storage_format`). `#if exists` never uses the second search, because that could change shaders that already work. It's built without asserts, because broken shaders trigger them
- `compileShader` in `reshade_parser.cpp` is the only place that runs the compiler. `__RESHADE__` there has to be the version of `src/reshade/`, and `RENAMED_FUNCTIONS` are macros that ReShade adds outside of its compiler
- Textures with one or three dimensions can load `.cube` files. `LutCube` reads them, also for the built-in LUT effect. Like in ReShade, the domain in the file changes the colors of the LUT
- Techniques with the annotation `timeout` stop after that many milliseconds, but always run for at least one frame. The effects' commands are only recorded once, so `stopTechniques` in `basalt.cpp` waits for the GPU and records them again without those techniques. A stopped pass that draws to the screen still copies the picture, because the other passes keep their images

### ImGui Overlay (imgui_overlay.cpp)

In-game UI toggled with End key (configurable). The overlay:
- Reads parameters directly from EffectRegistry
- Writes changes directly to EffectRegistry
- Triggers effect reload when Apply is clicked
- Calls all effects of the config "selected" (`getSelectedEffects`). The rows that the user marked with Ctrl or Shift are "highlighted" (`HighlightedEffects`), and the actions in `view_effect_menu.cpp` change all of them
- Undo and redo (`view_undo.cpp`) work with copies of everything that belongs to the config (`EffectsSnapshot`), not with single actions. After a click or a key, `EffectHistory` compares the registry with the last copy and adds a step if something is different, so new options in the Effects tab only need to be in `EffectsSnapshot`. Changes without a click or a key have to call `checkEffectHistory`. Saved files never change with an undo

`view_configs.cpp` is the dialog with all saved configs, and `src/overlay/configs/config_row.cpp` is one row of it with its menu and questions. A row only returns what the user wants (`ConfigRequest`), `handleConfigRequest` does it. When a config is renamed, everything that knows its path or name has to follow: the defaults of all games, the loaded `Config` and the undo steps (`RenamedConfig`). In dialogs that can have another popup on top, B may only close them if `GamepadNavigation::isOnTop`.

`FileBrowser` (`src/overlay/file_browser/`) selects files and folders. It's a subclass of ImGuiFileDialog (`src/imgui/file_dialog/`, version 0.6.8), which reads the folders and draws the list. Don't change the library: its settings are in `ImGuiFileDialogConfig.h`, and everything else can be overridden. There's only one browser (`getFileBrowser`): `open` says who asked, and only `render` with the same owner gets the answer. Bookmarks and recent folders are only checked after a click, because they can be on a network drive that doesn't answer. The last and recent folders are in `file_browser.conf`, shared by all games. The library only opens folders with a double-click, so `openWithGamepad` does it for A. On a file, the first press only selects it, and a second one or Start chooses it. After each folder change, the gamepad goes to a row of the new list (`findRowToFocus`). Its windows need `ImGuiChildFlags_NavFlattened` too, and for the list that only works with `flattenNextWindow`.

### Patch Notes

`src/patch_notes.cpp` has the patch notes, newest first. The first entry's version is the current version, there's no other place for it. `view_patch_notes.cpp` shows them, and opens by itself until the user closes it once (`seenPatchNotes` in `vkBasalt.conf`).

- Add to the first entry when users would notice a change. After a release, start a new entry with the next version
- The version has to be the same as the release's tag, without the `v`
- `BUILD_NUMBER` comes from git in every build, like `pkgver` in the AUR packages

### Effect Times

`EffectTimer` (`effect_timer.hpp`) writes a GPU timestamp before the first effect and after each one, in the effect command buffers of each swapchain image. The results are only read while the overlay is open, right before the same image is submitted again, and never waited for. `renderEffectTimes` shows them in the Diagnostics tab. The work for keeping effects off the HUD isn't included.

### Key Structures

- **LogicalDevice** (`logical_device.hpp`): Wraps VkDevice with dispatch tables and queue info
- **LogicalSwapchain** (`logical_swapchain.hpp`): Per-swapchain state including effects vector, command buffers, and semaphores
- **EffectRegistry** (`effect_registry.hpp`): **THE** source of truth for effect configs and parameter values
- **EffectConfig** (`effect_config.hpp`): Per-effect configuration including parameters

### HUD Finder

`src/hud_finder/` finds where the game starts to draw its HUD and copies the image right before that, so that effects can leave the HUD alone. It needs the `hudDetection`, `frameRecording` or `depthCapture` setting to be on when the game starts (`SettingsManager::needsFrameRecorder`), because the hooks are only installed then. `maskHud` (saved with each config, in `EffectRegistry`) can be switched at any time, but does nothing without the hooks.

- `HudCommands` follows one command buffer while the game fills it. The HUD starts after the last full-screen draw to a screen-sized image that's only followed by blended draws without depth writes
- `HudFinder` puts the command buffers of a frame together in the order they're submitted. What it finds is the `HudSpot` that the next frames make a `HudCopy` at
- Images without all three colors are ignored (`canBePicture`). Shadows are often drawn to one, on top of something that covers it, and that looks like a HUD
- Some Unreal games draw the finished picture as a grid of 32x20 rectangles, so 3840 vertices count as a full-screen draw too. Objects in the world can have as many, so that's only for passes without a depth image
- Menus can have opaque rectangles behind their text, for example Unreal's blurred panels. They look like full-screen draws, so `PanelFinder` counts their pixels with an occlusion query and remembers the shaders of the small ones. `HudCommands` then takes those as part of the HUD. The answer comes about 4 frames late, so the first frames of a new menu are still wrong
- `PanelFinder` only measures while a frame has something that could be a panel (`KnownPanels::needsSizes`). It goes on for shaders that it knows, because a game can use the same one for the whole screen later. A shader that does both in one frame counts as full-screen
- DXVK starts a new command buffer whenever the GPU is about to run out of work, also right before the HUD or in the middle of it. That's why there's a second place for the copy, at the end of the full-screen draw's pass (`AFTER_COVER`). Without it, the HUD flickers when the game is slow
- The copy is made in the game's own command buffer. In the middle of a pass, that means ending the pass and starting it again (`RestartedRendering`), which isn't possible while a query is active
- Many native Vulkan games use render pass objects (`vkCmdBeginRenderPass`). For those, the hook of `vkCreateRenderPass` also makes a continuation: the same render pass, but it loads what was drawn before. Vulkan calls the two compatible, so the game's framebuffers and pipelines work with both. Passes that don't keep a color image, or that resolve something before their last subpass, have none and can't be split. The canvas doesn't work with render pass objects yet
- Unity 6 with Vulkan draws the finished picture and the HUD in two subpasses of the same render pass. A copy isn't possible between them, so `HudCommands::nextSubpass` ends the pass there, makes the copy, and goes back to the same subpass before the game goes on. Unity also doesn't keep the depth and stencil image of that pass, so the hooks change that (`keep` in `hooks.cpp`)
- The hooks add `TRANSFER_SRC` to the game's color images, because native games often don't allow copies
- With `maskHud`, the effects read one of the images in `MaskedInput`, and `EffectInput` chooses which one. Two of them are the copies for `BEFORE_HUD` and `AFTER_COVER`: `HudCopy` blits straight into them in the game's command buffer, so there's no second copy. The third one is drawn by `EffectInput`, for everything that can't be read directly: frames without a copy (it gets the finished image), upside-down copies, corrected colors, and games where only one of the copy and the swapchain is sRGB
- The effects are recorded once for each image in `MaskedInput`, because the choice can change with every frame. Their image index is the one in `MaskedInput` then, not the swapchain image's
- `EffectOutput` runs `HudMaskEffect` after the other effects: pixels that differ between that image and the finished image are HUD and come from the finished image
- With `effectsBehindHud`, every HUD draw is also done on the two images of `HudCanvas`. One starts black and one grey, so their difference tells how see-through the HUD is, and the effects stay visible behind it (`hud_canvas.frag.glsl`). `HudCommands::goToNextImage` switches between the game's pass and ours. The state of the command buffer stays the same, so only the draw has to be repeated
- The next HUD draw starts on the image where the last one ended, so the game's own pass isn't always the open one. Call `returnToGame` before everything that only the game's image can get, like a query. The wait between two draws takes most of the time and can't be left out: each draw needs the last one on the same image
- The canvas passes use the game's own depth and stencil image. Draws that count in the stencil image can't be done twice (`canDrawAgain`), and neither can draws in a query. A frame only uses the canvas if all of its HUD draws are on it (`ImageHistories::isOnCanvas`), otherwise it compares the images
- Some games change the colors of the whole image after the HUD. With `adjustToColorCorrection`, there's a second copy right after the HUD, of only 64x64 pixels (`AFTER_HUD`). `ColorChange` compares it with the finished image and learns a curve for each color channel. Both images have the HUD, so the HUD can't be mistaken for a color change. `ColorCorrection` then draws the image without the HUD in the finished colors (`HudInputEffect`), and `hud_canvas.frag.glsl` is compiled a second time with `CHANGES_COLORS`
- `HudInputEffect` finds the HUD without a copy from after it: that's where the finished image isn't what the curve makes of the image from before the HUD. How far off the curve can be (its alpha value) has to be allowed for, otherwise the effects are missing in places while the game fades to black
- Without a color change, `ColorChange::getCurve` is null and everything works as if the option was off. Keep it that way: things that are drawn after the HUD, like the Steam overlay, must not be learned as a color change
- Changes that aren't the same everywhere (dark corners) or that mix the color channels (saturation) don't fit a curve and aren't corrected. The debug window says so
- `FlipFinder` and `ColorCorrection` read small images back with `ImageComparison`. A frame only has one fence for that (`PresentCommands::fence`), so they take turns
- Unity games can draw upside down and turn the image around after the HUD. `FlipFinder` compares the copy with the finished image to find out, and `UprightCopy` draws the copy the right way up
- Command buffers of the game keep a reference to the `HudCopy` they use, so it's only destroyed when the GPU is done with it
- `getTrackedCommandBuffer` finds the state of a command buffer without a lock. Use it instead of `findDevice` in functions that are called for every draw

### Depth Finder

`src/depth_finder/` finds the depth image that the game draws its world to and copies it for the effects (`ReshadeEffect::useDepthImage`). It needs the `depthCapture` setting to be on when the game starts, and does nothing (`isActive`) until an active effect reads the depth. It uses the hooks of the frame recorder.

- `DepthCommands` follows one command buffer, like `HudCommands`. It counts the vertices that are drawn to each depth image with the screen's shape. `DepthFinder` puts the command buffers of a frame together: the world is the image with the most vertices since its last clear
- The next frames copy that image at the end of each pass that draws to it (`DepthTask`), in the game's own command buffer. Reading it when the frame is presented is too late: the game can have cleared it or used its memory for something else
- Games that draw a weapon on top of the world clear the depth before that, often in the middle of a pass. `finishBeforeClear` splits the pass there with `RestartedRendering`
- A command buffer that doesn't have the last clear of the image can't know if it's the world, so its copy goes to a second image (`FROM_MIDDLE`). `DepthInput` moves that to the image that the effects read if it was the world
- Anti-aliased depth is resolved with an empty pass (`DepthCopy::resolveFrom`). That only works for games that use `vkCmdBeginRendering`
- The value that the game clears the depth to tells if it's reversed. `createEffect` gives that to the shaders as `RESHADE_DEPTH_INPUT_IS_REVERSED`, so all effects are loaded again when it changes
- The hooks add `TRANSFER_SRC` to the game's depth images and replace the store op `DONT_CARE`. `vkGetDeviceImageMemoryRequirements` has to get the same change as `vkCreateImage`
- `DrawState` (`src/hud_finder/draw_state.hpp`) knows the pipeline and the depth and stencil settings of a command buffer, for both finders

### Input Handling

`GameWindow` (`game_window.hpp`) is what a swapchain presents to, and decides whether the input comes from X11 or Wayland.

X11-based keyboard/mouse input (`keyboard_input_x11.cpp`, `mouse_input.cpp`) compiled as separate static libraries to avoid symbol conflicts with X11 headers. `game_window.cpp` finds the window of the swapchain and whether the game is focused: key bindings and overlay input are ignored when it isn't. `updateKeys` reads the X11 key events once per frame and only asks for the held keys (`XQueryKeymap`) after one, because the game waits for that answer. `input_blocker.cpp` captures the mouse devices while the overlay is open, on its own thread and X11 connection. Closing that connection is the only way it releases them, and it must never grab the keyboard.

On native Wayland, `wayland_connection.cpp` listens on the game's own connection, with its own event queue. A protocol error there closes the game. Only use it in calls where the game has to keep the connection open, and never wait for the compositor. `wayland_keyboard.cpp` handles the keys and `wayland_pointer.cpp` the mouse, which only exists while the overlay is open. `wayland_surface_size.cpp` estimates the size that mouse positions are relative to. Never bind `wl_output` on the game's connection: compositors then send it to the game's surface listener, which crashes GLFW 3.3. `wayland_input_cover.cpp` blocks the mouse with an invisible surface on top of the game's surface, so the game sees it on a surface it doesn't know. `wayland_refocus.cpp` makes the compositor notice that surface when the mouse can't move. It briefly covers the whole screen, so the requests to show and remove it must stay in one message, and it must stay on our own connection (`wayland_own_display.cpp`). The keyboard can't be blocked.

`src/gamepad/` reads gamepads from `/dev/input`. `updateGamepads` only opens devices that sysfs calls a gamepad, and notices new ones with inotify. The state is asked once per frame instead of reading events, so the game still gets all of them, and only while a shortcut is set or the overlay is open. Steam Input shows the same gamepad a second time, so once Steam's own was used, the others are ignored. `gamepad_blocker.cpp` keeps the gamepads that the overlay uses away from the game (`EVIOCGRAB`), but we can still ask for their state. It has its own thread, because giving one back can take longer than a frame, and so that a frozen game doesn't keep them. Blocking only starts while nothing is held, and ends when the buttons are released: Linux never tells the game what it missed. Programs that read a gamepad through hidraw, like SDL and Proton with PlayStation gamepads, can't be blocked. With Steam Input they can, because the game uses Steam's gamepad then. `GamepadNavigation` (`src/overlay/gamepad_navigation.hpp`) gives the state to ImGui. Buttons that are held when the overlay opens do nothing until they're released. Child windows need `ImGuiChildFlags_NavFlattened`, otherwise the D-pad stops at them. `loopNavigation` goes from the last row of a tab to the first one and back, and has to be called before the tab's `ImGui::End`. ImGui needs the real frame time (`DeltaTime`), otherwise one press counts as many at high frame rates. ImGui has its own uses for X and Y, so the row of an effect takes them with `SetKeyOwner` (`updateGamepadOnEffect`). While L2 is held, `WindowMover` moves and resizes the focused window and ImGui doesn't get the stick and the D-pad. Pinned tabs are in the dock space, so it moves the border next to them instead (`moveBorder`). While R2 is held, `TabMover` pins the focused tab to a side of the screen, moves it along the tabs and windows or takes it out. The order of the tabs is always the one on the screen (`getAllTabs`), because users can change it. Both do nothing together with other buttons, because L2 and R2 are part of the shortcut (`HeldButton`). `ScreenKeyboard` (`src/overlay/screen_keyboard/`) types into the active text field. It adds its letters to `KeyboardState`, like a real keyboard, and ImGui doesn't get the gamepad until the typing is over: for a text field, A, B and Y have other meanings there. ImGui does nothing when A is pressed on a text field, so call `allowTypingWithA` before each new one. Searches that only appear while someone types have to be visible while `isGamepadInUse`. On a slider, L1 and R1 are sent to ImGui as one big step of the D-pad (`replaceWithBigSteps`). Button names and the gamepad's help are only shown while `isGamepadInUse`, which is over as soon as the mouse or keyboard is used.

`Clipboard` (`clipboard.hpp`) reads what was copied, only after Ctrl+V or a click, and sets a new text. The game itself can have the clipboard, so never wait for the answer: call `takeText` every frame. X11 games use `clipboard_x11.cpp`. Native Wayland uses `wayland_clipboard.cpp`, which needs the data-control protocol, and falls back to X11 on compositors without it, like GNOME. Never create a `wl_data_device` on the game's connection: GNOME then stops telling the game about the clipboard. A text that we copied has to be given to every program that pastes it, as long as nothing else is copied. `clipboard_owner.cpp` does that on its own thread, because the game can stop drawing frames.

Pasted text can be a ReShade preset or effects that were copied with Ctrl+C, which are the same lines as in a config file (`config_effects.cpp`). Pasted effects are first written to the `Config` in memory (`copyEffect`), and then `EffectRegistry` creates them from there. Other text goes to the active text field.

## Code Patterns

- **Thread safety**: `globalLock` protects all maps and is never held while calling the next layer. `effectLock` protects effects, config and overlay. `LogicalDevice::queueLock` protects the graphics queue shared with the game: submit and wait only through `queue.hpp`
- **Hooks**: return them to the game only through `GETPROCADDR` or `getHook` (`thread_exit.hpp`). Wine ends threads with a signal that aborts the game if it arrives inside our C++ code. That's too slow for functions that the game calls for every draw: those use `getDrawHook` (`frame_recorder/hooks.cpp`), and nothing they call can have a destructor
- **Globals**: hooks can still run while the game exits, so objects they use are never destroyed (`auto& x = *new X()`)
- **Memory management**: `std::shared_ptr` for LogicalDevice, LogicalSwapchain
- **Format handling**: Always consider SRGB vs UNORM variants (`format.cpp`)
- **Logging**: Use `Logger::debug()`, `Logger::info()`, `Logger::err()`
- **Registry access**: Always use `EffectRegistry` for parameter values, never read from Config at runtime

## Code Style

- **Avoid nested ifs**: Keep code flat with single-level indentation where possible. Use early returns, early continues, and guard clauses instead of nesting conditions.
  ```cpp
  // Bad - deeply nested
  if (condition1) {
      if (condition2) {
          if (condition3) {
              doSomething();
          }
      }
  }

  // Good - flat with early returns
  if (!condition1)
      return;
  if (!condition2)
      return;
  if (!condition3)
      return;
  doSomething();
  ```

## Environment Variables

- `ENABLE_VKBASALT_OVERLAY=1` - Enable the layer
- `DISABLE_VKBASALT_OVERLAY=1` - Force disable
- `ENABLE_VKBASALT=1`, `DISABLE_VKBASALT=1` - The old names, they still work
- `VKBASALT_LOG_LEVEL=debug` - Log levels: trace, debug, info, warn, error, none
- `VKBASALT_LOG_FILE=/path/to/log` - Output to file instead of stderr
- `VKBASALT_CONFIG_FILE=/path/to/conf` - Override config location

The layer has two files for the Vulkan loader, because the loader only reads one enable and one disable variable from each. `config/meson.build` makes both from `vkBasalt-overlay.json.in`:
- `vkBasalt-overlay.json` (`VK_LAYER_VKBASALT_OVERLAY_post_processing`): `ENABLE_VKBASALT_OVERLAY`. Keep this name, people have it in `VK_INSTANCE_LAYERS`
- `vkBasalt-overlay-compat.json` (`VK_LAYER_VKBASALT_OVERLAY_compat`): `ENABLE_VKBASALT`, for old launch options. The original vkBasalt uses the same variable, and GE-Proton loads its own copy of it

Never let both load in one process: they're the same library, so it would call itself forever. `layer_loading.cpp` decides that in the function that the loader calls first (`vkBasalt_Negotiate`, `vkBasalt_NegotiateCompat`), and the loader skips the layer if it fails. The first file isn't used in gamescope, because the game in it loads the layer too. The second one is, because gamescope removes `ENABLE_VKBASALT` before it starts the game.

## User Preferences

- **File organization**: Proactively suggest splitting code into separate files when a file gets too large or a distinct responsibility emerges. Always inform the user before refactoring.
- **After meson reconfigure (debug only)**: During development, the library_path in `build/config/vkBasalt-overlay.json` and `build/config/vkBasalt-overlay-compat.json` may revert to relative path. Run `./build-debug.sh` or manually edit both to fix `library_path` to absolute path: `/home/boux/repo/vkBasalt/build/src/libvkbasalt-overlay.so`. This is not needed for actual builds/releases.
