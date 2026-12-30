#!/usr/bin/env python3
"""Runs the test game with two versions of vkBasalt and compares the pictures. See README.md."""

import argparse
import hashlib
import json
import os
import shutil
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from dataclasses import dataclass, replace
from functools import cache
from io import BytesIO
from pathlib import Path

from PIL import Image, ImageChops

from cases import CASES, Case

TESTS = Path(__file__).resolve().parent
ROOT = TESTS.parent
BUILDS = ROOT / "build-tests"
RESULTS = BUILDS / "results"
EFFECTS = TESTS / "effects"

WORKING_TREE = "working-tree"
FRAMES = 200
LAST_FRAMES = f"{FRAMES - 4}-4"  # One for each image of the swapchain
TIMEOUT = 60
LAYER = "vkBasalt-overlay.json"
KEPT_VARIABLES = ("PATH", "VK_ADD_LAYER_PATH", "VK_DRIVER_FILES", "VK_ICD_FILENAMES")


@dataclass(frozen=True)
class Run:
    pictures: dict[str, bytes]
    problems: tuple[str, ...]

    @property
    def hashes(self):
        return [hashlib.sha256(picture).hexdigest() for picture in self.pictures.values()]


def run_quietly(*command, **options):
    result = subprocess.run(("nice", "-n19", *map(str, command)), capture_output=True, text=True, **options)
    if result.returncode:
        sys.exit(f"{' '.join(map(str, command))} failed:\n{result.stdout[-3000:]}{result.stderr[-3000:]}")
    return result.stdout


def build(source, folder, jobs, *options):
    if not (folder / "build.ninja").exists():
        run_quietly("meson", "setup", folder, source, *options)
    run_quietly("ninja", "-C", folder, "-j", jobs)


def get_source(version):
    if version == WORKING_TREE:
        return ROOT, BUILDS / WORKING_TREE

    commit = run_quietly("git", "-C", ROOT, "rev-parse", "--verify", f"{version}^{{commit}}").strip()
    folder = BUILDS / commit[:12]
    source = folder / "source"
    if not source.exists():
        source.mkdir(parents=True)
        archive = subprocess.run(("git", "-C", ROOT, "archive", commit), capture_output=True, check=True).stdout
        subprocess.run(("tar", "-x", "-C", source), input=archive, check=True)
    return source, folder / "build"


def build_version(version, jobs):
    """Returns the folder with the layer file for the Vulkan loader"""
    print(f"building {version}", flush=True)
    source, folder = get_source(version)
    build(source, folder, jobs, "--buildtype=release")

    layer = json.loads((folder / "config" / LAYER).read_text())
    layer["layer"]["library_path"] = str(folder / "src" / "libvkbasalt-overlay.so")
    layer_folder = folder / "layer"
    layer_folder.mkdir(exist_ok=True)
    (layer_folder / LAYER).write_text(json.dumps(layer))
    return layer_folder


def write_config(path, values):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text("".join(f"{name} = {value}\n" for name, value in values.items()))


def get_effect_source(effect):
    shader = EFFECTS / "shaders" / f"{effect.split('.')[0]}.fx"
    return shader if shader.exists() else effect.split(".")[0]


def write_configs(home, case):
    values = {name: value.format(effects=EFFECTS) for name, value in case.config.items()}
    sources = {effect: get_effect_source(effect) for effect in case.effects}
    write_config(home / "test.conf", {"effects": ":".join(case.effects)} | sources | values)
    write_config(home / "vkBasalt-overlay/vkBasalt.conf", case.settings)
    write_config(home / "vkBasalt-overlay/shader_manager.conf", {"parentDir": EFFECTS, "shaderPath": EFFECTS / "shaders", "texturePath": EFFECTS / "textures"})


def get_environment(home, layer_folder):
    environment = {name: os.environ[name] for name in KEPT_VARIABLES if name in os.environ}
    environment |= {
        "HOME": home,
        "XDG_CONFIG_HOME": home,
        "XDG_CACHE_HOME": home / "cache",
        "VK_IMPLICIT_LAYER_PATH": layer_folder or home,
        "VK_INSTANCE_LAYERS": "VK_LAYER_LUNARG_screenshot",
        "VK_SCREENSHOT_FRAMES": LAST_FRAMES,
        "VK_SCREENSHOT_DIR": home,
        "VKBASALT_CONFIG_FILE": home / "test.conf",
        "VKBASALT_LOG_FILE": home / "log.txt",
    }
    if layer_folder:
        environment["ENABLE_VKBASALT_OVERLAY"] = "1"
    return {name: str(value) for name, value in environment.items()}


def find_problems(home, layer_folder, process, pictures):
    problems = []
    if process.returncode:
        problems.append(f"the game ended with {process.returncode}: {process.stdout[-300:].strip()}")
    if not pictures:
        problems.append("there are no pictures, is vulkan-extra-layers installed?")

    log = home / "log.txt"
    lines = log.read_text(errors="replace").splitlines() if log.exists() else []
    problems += [line for line in lines if line.startswith("vkBasalt err")]
    if layer_folder and not lines:
        problems.append("vkBasalt wasn't loaded")
    return tuple(problems)


def run_game(case, layer_folder):
    with tempfile.TemporaryDirectory(prefix="vkbasalt-test-") as folder:
        home = Path(folder)
        write_configs(home, case)
        command = ("nice", "-n19", BUILDS / "game/test-game", f"--frames={FRAMES}", *case.game)
        try:
            process = subprocess.run(
                command, env=get_environment(home, layer_folder), stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=TIMEOUT)
        except subprocess.TimeoutExpired:
            return Run({}, (f"the game didn't end in {TIMEOUT} seconds",))
        pictures = {path.stem: path.read_bytes() for path in sorted(home.glob("*.ppm"))}
        return Run(pictures, find_problems(home, layer_folder, process, pictures))


@cache
def run_without_vkbasalt(game):
    return run_game(Case("without-vkbasalt", game=game), None)


def save_picture(case, name, picture):
    folder = RESULTS / case.name
    folder.mkdir(parents=True, exist_ok=True)
    image = Image.open(BytesIO(picture)).convert("RGB")
    image.save(folder / f"{name}.png")
    return image


def save_difference(case, old, new):
    """Returns how much is different, in words"""
    frame = next(frame for frame in old.pictures if old.pictures[frame] != new.pictures.get(frame))
    if frame not in new.pictures:
        return "a picture is missing"

    old_image = save_picture(case, "old", old.pictures[frame])
    new_image = save_picture(case, "new", new.pictures[frame])
    if old_image.size != new_image.size:
        return "the size is different"

    difference = ImageChops.difference(old_image, new_image)
    red, green, blue = difference.split()
    largest = ImageChops.lighter(ImageChops.lighter(red, green), blue)
    largest.point(lambda value: 255 if value else 0).save(RESULTS / case.name / "difference.png")
    pixels = largest.size[0] * largest.size[1] - largest.histogram()[0]
    return f"{pixels} pixels are different, by up to {largest.getextrema()[1]} of 255, see {(RESULTS / case.name).relative_to(ROOT)}"


def find_wrong_picture(case, plain, name, run):
    changed = [a != b for a, b in zip(plain.hashes, run.hashes)]
    if case.changes_picture and not all(changed):
        return [f"{name}: the picture looks like the one without vkBasalt"]
    if not case.changes_picture and any(changed):
        return [f"{name}: the picture should look like the one without vkBasalt"]
    return []


def without(values, removed):
    return {name: value for name, value in values.items() if name != removed}


def find_unused_options(case, layer_folder, hashes):
    if not case.changes_picture or not case.needs_options:
        return []

    variants = {option: replace(case, config=without(case.config, option)) for option in case.config}
    variants |= {option: replace(case, settings=without(case.settings, option)) for option in case.settings}
    return [f"{option} makes no difference in this case" for option, variant in variants.items() if run_game(variant, layer_folder).hashes == hashes]


def check(case, old_layer, new_layer, keeps_pictures):
    """Returns what is wrong"""
    plain = run_without_vkbasalt(case.game)
    old = run_game(case, old_layer)
    new = run_game(case, new_layer)

    runs = (("old", old), ("new", new))
    problems = [f"without vkBasalt: {problem}" for problem in plain.problems]
    problems += [f"{name}: {problem}" for name, run in runs for problem in run.problems]
    if problems:
        return problems

    problems = [problem for name, run in runs for problem in find_wrong_picture(case, plain, name, run)]
    problems += find_unused_options(case, old_layer, old.hashes)
    if old.hashes != new.hashes:
        problems.append(save_difference(case, old, new))
    elif keeps_pictures:
        save_picture(case, "new", next(iter(new.pictures.values())))
    return problems


def read_arguments():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("old", nargs="?", default="develop", help="a branch, tag or commit (default: develop)")
    parser.add_argument("new", nargs="?", default=WORKING_TREE, help="the same, or by default what's in the working tree")
    parser.add_argument("--only", default="", help="only the cases with this in their name")
    parser.add_argument("--pictures", action="store_true", help="save a picture of every case, not only of those that are different")
    parser.add_argument("--jobs", type=int, default=4, help="how many compilers or games run at the same time (default: 4)")
    return parser.parse_args()


def main():
    arguments = read_arguments()
    build(TESTS, BUILDS / "game", arguments.jobs)
    old_layer, new_layer = (build_version(version, arguments.jobs) for version in (arguments.old, arguments.new))
    shutil.rmtree(RESULTS, ignore_errors=True)

    cases = [case for case in CASES if arguments.only in case.name]
    failed = 0
    with ThreadPoolExecutor(arguments.jobs) as pool:
        for case, problems in zip(cases, pool.map(lambda case: check(case, old_layer, new_layer, arguments.pictures), cases)):
            failed += bool(problems)
            print(f"{'FAILED' if problems else 'ok':7}{case.name}", *(f"         {problem}" for problem in problems), sep="\n", flush=True)

    print(f"\n{len(cases) - failed} of {len(cases)} are the same")
    return 1 if failed or not cases else 0


if __name__ == "__main__":
    sys.exit(main())
