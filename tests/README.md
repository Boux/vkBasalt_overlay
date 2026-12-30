# Tests

`compare.py` runs a small test game with two versions of vkBasalt and compares the pictures, pixel by pixel. Use it before and after big changes to see if anything looks different.

```bash
sudo pacman -S vulkan-extra-layers python-pillow

tests/compare.py                  # your working tree against develop
tests/compare.py v0.3.2           # against another branch, tag or commit
tests/compare.py develop my-fix   # two versions, without your working tree
tests/compare.py --only hud       # only the cases with "hud" in their name
tests/compare.py --pictures       # save a picture of every case, to look at them
```

It builds both versions itself, in `build-tests/`. The game has no window, so you can keep using your computer. If it gets slow, use `--jobs 2`: that many compilers or games run at the same time, normally 4.

If a picture is different, `build-tests/results/` has the old one, the new one, and a black picture where every different pixel is white. A difference isn't always a bug, but you should know why it's there.

## Adding a case

Add it to `cases.py`. Every fix for something you can see should get one.

- `game/` is the test game. Its options (`game/options.hpp`) are the things that real games do differently, like drawing upside down or clearing the depth before the weapon
- `effects/shaders/` has a small ReShade shader for each group of features

These things make a case fail, even if both versions give the same picture:

- vkBasalt logs an error
- The picture looks like the one without vkBasalt. Use `changes_picture=False` if it has to
- An option in `config` or `settings` makes no difference, so the case doesn't test it

A case has to give the same picture every time. Check that with `tests/compare.py develop develop`. Shaders that use the time or random numbers can't be tested like this.

## What it doesn't test

- The overlay, the keyboard and the mouse
- D3D11, D3D12 and 32-bit games
- Render pass objects (`vkCmdBeginRenderPass`), anti-aliased depth and HDR
- Missing waits between GPU commands. The picture can look right on one GPU and wrong on another
- Speed
- Other GPUs than yours
