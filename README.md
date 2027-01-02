# vkBasalt Overlay

Use [ReShade](https://reshade.me) shaders and presets in Linux games, and change the effects while you play with an in-game overlay. It works with Steam, Lutris and Proton, for games that use DirectX (through DXVK and VKD3D-Proton) or Vulkan.

This is a Vulkan post-processing layer based on vkBasalt. It's not an official ReShade project.

Update video: https://www.youtube.com/watch?v=q38Ovnun6pw

Old feature showcase (outdated): https://www.youtube.com/watch?v=_KJTToAynr0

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

## Fork Notice
This is a fork of [vkBasalt](https://github.com/DadSchoorse/vkBasalt) with an experimental ImGui overlay for in-game effect configuration. Most of this fork was written with vibe-coding. I won't even pretend to own any of this code as I am not a C++ or Vulkan dev. I'm a webdev, I do CSS and I enjoy it. My monkey brain is too small for this low level stuff. I wanted these features in vkBasalt since forever so I just asked the AI to do it for me.

**If you want to request features, it is encouraged to do so in the issues section. I pretty much added all I wanted in terms of features, but maybe there's some things I've overlooked. Also, the only reason I'm not releasing as version 1.0.0 yet is because I only tested on a laptop with an AMD GPU. So if you have other hardware, bug reports are appreciated.**

## Quick setup

### 1. Install from AUR
```zsh
yay -S vkbasalt-overlay-git
yay -S lib32-vkbasalt-overlay-git # for 32-bit games
```
or [build it yourself](#installation). Some older games also need the [32-bit package](#32-bit-games).

### 2. Add steam launch options to any game
```
ENABLE_VKBASALT_OVERLAY=1 %command%
```
other options [here](#usage).

### 3. Add shaders

If you have shaders, put the `Shaders` and `Textures` folders in `~/.config/vkBasalt_overlay/reshade/` or any folder that you configured in the overlay's settings. If you have a reshade preset, you can import the file, or copy-paste its contents directly on the overlay. It will get imported and missing shaders can be auto-downloaded with one click, as long as it's publically available and not a paid shader.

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
- **Gamepad support** - open the overlay with `L2+R2+L3+R3` and use it without a mouse
- **Add/remove/reorder effects** without restart
- **Parameter sliders** for all types (float, int, bool, vectors). Right-click one to type a number, hold `Shift` while dragging for small changes, double-click to reset it. Colors have a color picker
- **Preprocessor definitions** - edit `#define` values directly
- **Multiple effect instances** - use the same effect multiple times (e.g., cas.1, cas.2)
- **Copy and paste effects** - select them with `Ctrl` or `Shift` and a click, then `Ctrl+C` and `Ctrl+V`, for example into another config
- **Undo and redo** - `Ctrl+Z` and `Ctrl+Shift+Z` or `Ctrl+Y` in the Effects tab, also after switching to another config
- **Save/load named configs** - click `...` next to "Save" for the list. Right-click a config to rename or delete it
- **Default configs** - one for all games, and one for each game that needs its own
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
  
  Some shader files have several effects. Open the effect in the list to choose which ones run.
  
  ### ReShade presets
  
  1. Download a preset, for example from https://sfx.thelazy.net/games/, or copy its text
  2. In the overlay, click `...` next to the config name, then "Import ReShade preset...", and choose the file or the clipboard. For a copied preset, you can also press `Ctrl+V` anywhere in the overlay
  3. Effects without a shader are red. "Download" next to them gets the shader
  
  A preset from a file becomes a new config with the name of the file. A copied preset is only saved when you type a name for it and click "Save". Effects that you don't have yet stay in the config with all their values.
  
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
  
  Needs GCC 11 or newer, Meson, Ninja, glslang, SPIR-V Headers, Vulkan Headers, wayland-protocols, and the development files of libX11, libXi, libxkbcommon and Wayland.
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

  You can change all of this in the overlay.

  ### Keys

  | Key | What it does |
  |-----|--------------|
  | `Home` | Turn all effects on or off |
  | `End` | Open or close the overlay |
  | `F10` | Reload all effects and retry failed ones |

  They only work while the game window is focused.

  ### Gamepad

  | Button | What it does |
  |--------|--------------|
  | `L2+R2+L3+R3` | Open or close the overlay. You can pick other buttons in the Settings tab |
  | D-pad | Move, or change a value after pressing `A` on it. Up on the first row goes to the last one, and the other way around |
  | `A` / `B` | Select / go back |
  | `A` on a text field, `Y` on a slider | Type with an on-screen keyboard. `X` deletes, `Y` is a space, `Start` or `B` closes it. Hold `L2` for capitals or `R2` for symbols |
  | `X` | Select several effects |
  | `Y` or `Select` | Open the menu of an effect, or of all selected ones |
  | `L1` / `R1` | Change the tab. On a slider, after pressing `A` on it: big steps |
  | `Start` | Add the chosen effects, or choose the file or folder in the file browser |
  | Left stick | Scroll |
  | `L2` | Hold it to move the window with the left stick, or resize it with the D-pad |
  | `R2` | Hold it to change where the tab is. D-pad: pin it to a side of the screen, `L1` / `R1`: move it to the left or right, and from the end of a window into the next one, `A`: take it out |

  On a PlayStation gamepad, `X` is Square and `Y` is Triangle.

  ### Files

  Everything is in `~/.config/vkBasalt-overlay/`:
  - `vkBasalt.conf`: the Settings tab
  - `configs/`: your saved configs
  - `default_config`: the name of the default config for all games
  - `game_defaults/`: the default configs of single games. Each file has the game's Steam ID or the name of the program, and contains the name of a config
  - `reshade/`: downloaded shaders

  Configs from the original vkBasalt don't work with this fork.

  ### Keep effects off the HUD (experimental)

  Turn it on in the Effects tab. The first time, the overlay asks to turn on "HUD Detection", and you have to restart the game once.

  | Option | Turn it off if |
  |--------|----------------|
  | Show effects behind the HUD | the game gets slower, or its HUD looks wrong |
  | Adjust to the game's color correction | effects are missing, or the HUD looks wrong |
</details>

<details>
  <summary><h2>Known Limitations</h2></summary>
  
  - On native Wayland, with display scaling or a game resolution below that of the screen, the overlay cursor can be off until you move the mouse to the bottom right corner once
  - All techniques of a shader file run right after each other. Shaders that need other effects in between, like `UIMask` or `Splitscreen`, don't work as intended
  - Depth Capture doesn't work in every game. The "Frame" tab of the debug window shows what it found. Native Vulkan games that use render pass objects can't have anti-aliased (MSAA) depth. Upside-down depth isn't detected
  - HUD masking doesn't work in every game. If a game's HUD can't be drawn a second time, the game is shown without effects behind its see-through parts. If a game changes the picture after the HUD in a way that isn't the same everywhere, like darker corners, effects can be missing. In native Vulkan games that use render pass objects, effects aren't visible behind the HUD yet
  - Some games still react to the gamepad while the overlay is open, mostly to PlayStation and Nintendo gamepads. Turn on Steam Input for the game to fix that
  - Input blocking is experimental. It never blocks the keyboard outside of the game, and other windows still get the mouse if the game freezes or crashes
  - On native Wayland, input blocking can't block the keyboard, and the camera of some games still follows the mouse. On compositors without the layer shell protocol, like GNOME, the first click after opening or closing the overlay can go to the wrong place if the game has locked the cursor
</details>

## Credits

- Original vkBasalt by [@DadSchoorse](https://github.com/DadSchoorse)
- ReShade shader compiler by [@crosire](https://github.com/crosire)
- ImGui by [@ocornut](https://github.com/ocornut)
