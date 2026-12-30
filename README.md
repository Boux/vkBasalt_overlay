## Fork Notice
This is a fork of [vkBasalt](https://github.com/DadSchoorse/vkBasalt) with an experimental ImGui overlay for in-game effect configuration. Most of this fork was written with vibe-coding. I won't even pretend to own any of this code as I am not a C++ or Vulkan dev. I'm a webdev, I do CSS and I enjoy it. My monkey brain is too small for this low level stuff. I wanted these features in vkBasalt since forever so I just asked the AI to do it for me.

If you want to request features, feel free to do so, it's still pretty incomplete, and kind of buggy, it may or may not crash or freeze some games. Adding one of those CRT-Guest shaders to a game that already caps-out your GPU to 100% WILL freeze your game and you WILL need to switch to a different TTY to kill the process. Just a heads-up.

---

# vkBasalt Overlay

A Vulkan post-processing layer with an in-game GUI for real-time effect configuration.

Feature showcase (slightly outdated): https://www.youtube.com/watch?v=_KJTToAynr0

<details>
  <summary>Click to view screenshots</summary>
  <img width="1920" height="1080" alt="Screenshot_20251231_184224" src="https://github.com/user-attachments/assets/06f05dfd-b429-4f1d-bb5d-b9d49a1719b1" />
  <img width="1920" height="1080" alt="Screenshot_20251231_183856" src="https://github.com/user-attachments/assets/3ba85dc9-d3de-4795-bd3a-6bbc2028e0dd" />
  <img width="1920" height="1080" alt="Screenshot_20251231_183700" src="https://github.com/user-attachments/assets/195e44df-1cd6-47bd-b543-5ee431b53483" />
</details>

<details>
  <summary>Effects can be rendered without changing the HUD (experimental)</summary>
  <img width="1920" height="1080" alt="image" src="https://github.com/user-attachments/assets/888b3790-c112-4c55-a561-45400539bb2b" />
  <img width="1920" height="1080" alt="image" src="https://github.com/user-attachments/assets/e7c2a5f3-428e-4833-8b09-d598f56df202" />
</details>

## Quick setup

### 1. Install from AUR
```
yay -S vkbasalt-overlay-git
```
or [build it yourself](#installation). Some older games also need the [32-bit package](#32-bit-games).

### 2. Add steam launch options to any game
```
ENABLE_VKBASALT_OVERLAY=1 %command%
```
other options [here](#usage).

## Using GE-Proton? Read this first

> [!IMPORTANT]
> GE-Proton comes with its own copy of the original vkBasalt (checked with GE-Proton11-19), and `ENABLE_VKBASALT=1` turns on BOTH the original vkBasalt AND vkBasalt_overlay.
> Use `ENABLE_VKBASALT_OVERLAY=1`, **not** `ENABLE_VKBASALT=1`:
> ```
> ENABLE_VKBASALT_OVERLAY=1 %command%
> ```

`ENABLE_VKBASALT_OVERLAY` doesn't exist in v0.2.0 and older. But you can manually turn off the other vkBasalt instance from GE-Proton with this instead:
```
VK_LOADER_LAYERS_DISABLE=VK_LAYER_VKBASALT_post_processing ENABLE_VKBASALT=1 %command%
```

## Features

Upstream requires editing config files and restarting. This fork adds:

- **In-game overlay** (`End` key) with dockable windows
- **Add/remove/reorder effects** without restart
- **Parameter sliders** for all types (float, int, bool, vectors). Right-click one to type a number, hold `Shift` while dragging for small changes, double-click to reset it
- **Preprocessor definitions** - edit `#define` values directly
- **Multiple effect instances** - use the same effect multiple times (e.g., cas.1, cas.2)
- **Save/load named configs**
- **ReShade presets** - import a preset from a file or by pasting it
- **Shader download** - get missing shaders with one click
- **Shader manager** - browse and test ReShade shaders
- **Diagnostics** - FPS, frame time, GPU time and loading time of each effect, GPU/VRAM usage (AMD)
- **Debug window** - effect state, log viewer, error display
- **Auto-apply** - changes apply after configurable delay
- **No effect limit** - effects share their intermediate images
- **Graceful error handling** - failed effects show errors instead of crashing
- **Native Wayland** - the overlay works in native Wayland games and with `PROTON_ENABLE_WAYLAND=1`
- **HUD masking** (experimental) - keep effects off the game's menus, health bars and texts
- **Input blocking** - optionally keep the mouse away from the game while the overlay is open
- **Works with lsfg-vk** - see [frame generation](#frame-generation-with-lsfg-vk)

<details>
  <summary><h3>Effects That Use Depth</h3></summary>
    
  Effects like depth of field or fog need to know how far away things are. Turn on "Depth Capture" in the Settings tab for them, and restart the game once.
  
  It finds the depth of the game by itself, and also if it's reversed (`RESHADE_DEPTH_INPUT_IS_REVERSED`), so you don't have to edit `ReShade.fxh`. To check if it works, add the `DisplayDepth` effect: its right half has to be dark close to you and bright far away. That effect has its own "Reversed" option. Change it if everything is black.
  
  <img width="1920" height="1080" alt="image" src="https://github.com/user-attachments/assets/7e6665bc-c66d-4905-a26e-dd4fdf34df20" />
  <img width="1919" height="1080" alt="image" src="https://github.com/user-attachments/assets/a7b9ab82-dc16-450e-ac15-9b818bd76129" />
  <img width="1917" height="1048" alt="image" src="https://github.com/user-attachments/assets/9accb9c5-6eef-474e-aa51-300d3e2fdc75" />
</details>

<details>
  <summary><h3>ReShade Support</h3></summary>
  
  Try downloading shaders from these sources
  - https://github.com/crosire/reshade-shaders
  - https://github.com/HelelSingh/CRT-Guest-ReShade
  - https://github.com/kevinlekiller/reshade-steam-proton
  
  ### ReShade presets
  
  1. Download a preset, for example from https://sfx.thelazy.net/games/, or copy its text
  2. In the overlay, click `...` next to the config name, then "Import ReShade preset...", and choose the file or the clipboard. For a copied preset, you can also press `Ctrl+V` anywhere in the overlay
  3. Effects without a shader are red. "Download" next to them gets the shader
  
  The preset becomes a normal config that you can change and save. Effects that you don't have yet stay in the config with all their values.
  
  "Download" looks for the shader in the package list of ReShade's installer and downloads the whole package from GitHub into `~/.config/vkBasalt-overlay/reshade/`. It needs `curl`. Nothing is downloaded without a click.
  
  <img width="1920" height="1080" alt="image" src="https://github.com/user-attachments/assets/10f4506c-212a-4d9e-9cef-51f57ed2f96a" />
</details>

## Installation

You can keep the original vkBasalt installed, but [start games with the right variable](#using-it-next-to-the-original-vkbasalt).

### AUR
```zsh
yay -S vkbasalt-overlay-git
yay -S lib32-vkbasalt-overlay-git # for 32-bit games
```

<details>
  <summary><h3>From source</h3></summary>
  
  Needs GCC, Meson, Ninja, glslang, SPIR-V Headers, Vulkan Headers, wayland-protocols, and the development files of libX11, libXi, libxkbcommon and Wayland.
  ```bash
  git clone https://github.com/Boux/vkBasalt_overlay.git
  cd vkBasalt_overlay
  meson setup --buildtype=release --prefix=/usr build-release
  sudo ninja -C build-release install
  ```
</details>
<details>
  <summary><h3>32-bit games</h3></summary>
  
  With GE-Proton, you can use this launch option if you don't want to install the lib32 package (checked with GE-Proton11-19):
  ```
  PROTON_USE_WOW64=1 ENABLE_VKBASALT_OVERLAY=1 %command%
  ```
  
  To build the 32-bit version from source, install the 64-bit version first, then the 32-bit one with the 32-bit versions of the same libraries. `lib32` is the folder for 32-bit libraries on Arch, other distros can have a different one.
  ```bash
  CFLAGS=-m32 CXXFLAGS=-m32 PKG_CONFIG_PATH=/usr/lib32/pkgconfig meson setup --buildtype=release --prefix=/usr --libdir=lib32 -Dwith_json=false build-release32
  sudo ninja -C build-release32 install
  ```
</details>

## Usage

Enable the `ENABLE_VKBASALT_OVERLAY=1` env var to launch any game with the vkBasalt_overlay vulkan layer. `ENABLE_VKBASALT=1` also works for backwards compatibility reasons, but if you have the original vkBasalt installed, both instances will run at the same time. This can happen with GE-Proton, because it ships vkBasalt.

### Steam
Add to launch options:
```
ENABLE_VKBASALT_OVERLAY=1 %command%
```

### Lutris
1. Right-click game → Configure
2. System options → Environment variables
3. Add `ENABLE_VKBASALT_OVERLAY` = `1`

<details>
  <summary><h3>Frame generation with lsfg-vk</h3></summary>
  
  vkBasalt has to run after [lsfg-vk](https://lsfg-vk.dev), otherwise the overlay and pixel-based effects like dithering get distorted in the generated frames. Add `VK_INSTANCE_LAYERS` to your launch options to move vkBasalt to the end:
  ```
  VK_INSTANCE_LAYERS=VK_LAYER_VKBASALT_OVERLAY_post_processing ENABLE_VKBASALT_OVERLAY=1 %command%
  ```
  
  - Requires Vulkan loader 1.4.326 or newer, older versions ignore the order
  - Effects run on every displayed frame, so they cost about twice as much GPU time with a 2x multiplier
  - Effects also apply to MangoHud and the Steam overlay
  - To check the order, add `VK_LOADER_DEBUG=layer` and look for `vkCreateDevice layer callstack` in the output. vkBasalt should be the last layer before `<Device>`
</details>

<details>
  <summary><h3>Using it next to the original vkBasalt</h3></summary>
  
  Start games with `ENABLE_VKBASALT_OVERLAY=1`. The original doesn't react to it, so you can keep both installed.
  
  `ENABLE_VKBASALT=1` still works, but it's also the variable of the original. If both are there, both run: each applies its own effects, both react to the same keys, and it can crash. That's always the case [with GE-Proton](#using-ge-proton-read-this-first).
  
  To turn it off for one program, use `DISABLE_VKBASALT_OVERLAY=1`, or `DISABLE_VKBASALT=1` if it's started with `ENABLE_VKBASALT=1`.
</details>

<details>
  <summary><h3>gamescope</h3></summary>
    
  Use `ENABLE_VKBASALT_OVERLAY=1`, so that the effects run in the game. It doesn't matter if you set it before `gamescope` or after the `--`.
  
  With the old `ENABLE_VKBASALT=1` in front of `gamescope`, the effects run in gamescope itself instead of the game. "Keep effects off the HUD" and Depth Capture don't work there.
</details>

-------------------

<details>
  <summary><h2>Configuration</h2></summary>

  Configuration is stored in `~/.config/vkBasalt-overlay/`. All required config files and subfolders will be generated when vkBasalt_overlay is executed at least once. Note that configs from the original vkBasalt are not compatible with this fork, which is why I've changed the name of the config folder.
  
  ### Key Bindings
  
  | Key | Default | Description |
  |-----|---------|-------------|
  | Toggle Effects | `Home` | Enable/disable all effects |
  | Reload Effects | `F10` | Rebuild all effects and retry failed ones (edited config files are reloaded automatically) |
  | Toggle Overlay | `End` | Show/hide the overlay GUI |
  
  They only work while the game window is focused.
  
  ### Settings File
  
  The main settings are stored in `~/.config/vkBasalt-overlay/vkBasalt.conf`:
  
  ```ini
  # Key bindings
  toggleKey = Home
  reloadKey = F10
  overlayKey = End
  
  # Startup behavior
  enableOnLaunch = true
  depthCapture = off  # on or off, for effects like depth of field
  
  # Overlay options
  overlayBlockInput = false  # true blocks game input while the overlay is open
  autoApplyDelay = 200  # ms delay before auto-applying changes
  ```
  
  ReShade shader and texture paths are managed through the Shader Manager tab in the overlay.
  
  ### Saved Configs
  
  Save named configurations through the overlay GUI. They are stored in `~/.config/vkBasalt-overlay/configs/`. You can set any saved config as the default.
  
  "Keep effects off the HUD" is saved with the config too (`maskHud = true`). It needs "HUD Detection" in the Settings tab (`hudDetection = true` in `vkBasalt.conf`), which is off by default. The overlay asks if you want to turn it on, and you have to restart the game once after that.
  
  With "Show effects behind the HUD" (`effectsBehindHud`, on by default), you also see the effects through see-through menus and panels. The HUD is drawn three times for this, so turn it off if a game gets slower or its HUD looks wrong.
  
  Some games change the brightness or colors of the whole picture after drawing the HUD, for example with a gamma setting. "Adjust to the game's color correction" (`adjustToColorCorrection`, on by default) finds out how and adjusts the effects to it. Turn it off if effects are missing or the HUD looks wrong.
  
  ### Shader Files With Several Effects
  
  Some shader files have several effects in them, which ReShade calls techniques. For example, `RetroTV` can look like a composite, RF, S-Video or VGA signal. Open the effect in the list to choose which ones run. You can turn on more than one, and some shaders need that: `LightDoF` has one technique for the focus, one for the far blur and one for the near blur.
  
  The choice is saved with the config (`RetroTV.technique = VGA`, or `LightDoF.technique = LightDoF_AutoFocus:LightDoF_Near` for several), and imported presets bring their own.
</details>

<details>
  <summary><h2>Bugs and Jank</h2></summary>

  - By default, clicks on the overlay also reach the game behind it. Turn on "Block game input while overlay is open" in the Settings tab to stop that. On X11, the mouse then stays in the game window until you close the overlay or switch to another window.
  - Don't enable a bunch of GPU intensive shaders all at once when your GPU is already running at 100% usage. It can freeze your game or your entire system.  
</details>

<details>
  <summary><h2>Known Limitations</h2></summary>
  
  - On native Wayland, with display scaling or a game resolution below that of the screen, the overlay cursor can be off until you move the mouse to the bottom right corner once
  - All techniques of a shader file run right after each other. Shaders that need other effects in between, like `UIMask` or `Splitscreen`, don't work as intended
  - Shaders that use newer features of ReShade, like compute shaders, don't compile. Our copy of its compiler is from 2020. About a third of the shaders in ReShade's package list are affected
  - Depth Capture doesn't work in every game. The "Frame" tab of the debug window shows what it found. Native Vulkan games that use render pass objects can't have anti-aliased (MSAA) depth, and their depth is wrong if they clear it in the middle of a pass. Upside-down depth isn't detected
  - HUD masking doesn't work in every game. If a game's HUD can't be drawn a second time, the game is shown without effects behind its see-through parts. If a game changes the picture after the HUD in a way that isn't the same everywhere, like darker corners, effects can be missing. Native Vulkan games that use render pass objects aren't supported yet
  - Input blocking is experimental. It never blocks the keyboard outside of the game, and other windows still get the mouse if the game freezes or crashes
  - On native Wayland, input blocking can't block the keyboard, and the camera of some games still follows the mouse. On compositors without the layer shell protocol, like GNOME, the first click after opening or closing the overlay can go to the wrong place if the game has locked the cursor
</details>

## Credits

- Original vkBasalt by [@DadSchoorse](https://github.com/DadSchoorse)
- ReShade shader compiler by [@crosire](https://github.com/crosire)
- ImGui by [@ocornut](https://github.com/ocornut)
