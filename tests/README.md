# Tests

`compare.py` runs a small test game with two versions of vkBasalt and compares the pictures, pixel by pixel. Use it before and after big changes to see if anything looks different.

```bash
sudo pacman -S vulkan-extra-layers python-pillow

tests/compare.py                  # your working tree against develop
tests/compare.py v0.3.2           # against another branch, tag or commit
tests/compare.py develop my-fix   # two versions, without your working tree
tests/compare.py --only hud       # only the cases with "hud" in their name
tests/compare.py --pictures       # save a picture of every case, to look at them
tests/compare.py --speed          # measure which version is faster, instead of comparing pictures
```

It builds both versions itself, in `build-tests/`. The game has no window, so you can keep using your computer. If it gets slow, use `--jobs 2`: that many compilers or games run at the same time, normally 4.

If a picture is different, `build-tests/results/` has the old one, the new one, and a black picture where every different pixel is white. A difference isn't always a bug, but you should know why it's there.

## Speed

`--speed` measures about 20 of the cases, which takes 3 minutes. With `--only`, it measures any case with that in its name. It doesn't need `vulkan-extra-layers`.

```
Time per frame
  cas                         0.313 → 0.387 ms, 23.4% SLOWER
  smaa                        0.587 ms, the same

CPU work per frame, with thousands of draws
  depth-draws                 2.112 million cycles, the same
                              9.542 → 9.643 million instructions, 1.1% MORE
```

- Don't do anything else on the computer while it measures. Games, videos and builds make the numbers useless
- **Time per frame** is mostly the work of the GPU. The test game itself needs about 0.2 ms of it. Slowdowns of 7% are always found, 5% nearly always. Below 2%, it says "the same"
- **CPU work** is for the cases with 5000 draws per frame. Our hooks run for each of them, so a slower hook shows up here. The time would depend on the CPU's clock, so these are counted instead:
  - **Cycles** show expensive things, like a lock. Only changes of 10% or more count, because the same code can take 7% more when it's at another place in memory
  - **Instructions** are nearly the same every time, so they show small extra work. More of them doesn't always mean slower
- A difference is measured a second time before it's shown

## Adding a case

Add it to `cases.py`. Every fix for something you can see should get one.

- `game/` is the test game. Its options (`game/options.hpp`) are the things that real games do differently, like drawing upside down or clearing the depth before the weapon
- `effects/shaders/` has a small ReShade shader for each group of features
- `effects/packages/` has other shader packages, with files that have the same names as ours

These things make a case fail, even if both versions give the same picture:

- vkBasalt logs an error
- The picture looks like the one without vkBasalt. Use `changes_picture=False` if it has to
- An option in `config` or `settings` makes no difference, so the case doesn't test it

A case has to give the same picture every time. Check that with `tests/compare.py develop develop`. Shaders that use the time or random numbers can't be tested like this.

## What it doesn't test

- The overlay, the keyboard and the mouse
- D3D11, D3D12 and 32-bit games
- Anti-aliased depth and HDR
- Missing waits between GPU commands. The picture can look right on one GPU and wrong on another
- Stutters. `--speed` only looks at the fastest frames
- Speed in a real game, with its many pipelines, textures and threads
- Other GPUs than yours
