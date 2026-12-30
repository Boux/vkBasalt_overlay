"""Compares the pictures of two versions, pixel by pixel."""

import hashlib
import shutil
from concurrent.futures import ThreadPoolExecutor
from dataclasses import dataclass, replace
from functools import cache
from io import BytesIO

from PIL import Image, ImageChops

from cases import Case
from runs import make_home, run_game
from versions import BUILDS, ROOT

RESULTS = BUILDS / "results"
FRAMES = 200
LAST_FRAMES = f"{FRAMES - 4}-4"  # One for each image of the swapchain


@dataclass(frozen=True)
class Run:
    pictures: dict[str, bytes]
    problems: tuple[str, ...]

    @property
    def hashes(self):
        return [hashlib.sha256(picture).hexdigest() for picture in self.pictures.values()]


def take_pictures(case, layer_folder):
    with make_home(case) as home:
        screenshots = {"VK_INSTANCE_LAYERS": "VK_LAYER_LUNARG_screenshot", "VK_SCREENSHOT_FRAMES": LAST_FRAMES, "VK_SCREENSHOT_DIR": home}
        _, problems = run_game(case, layer_folder, home, f"--frames={FRAMES}", **screenshots)
        pictures = {path.stem: path.read_bytes() for path in sorted(home.glob("*.ppm"))}
        if not pictures:
            problems += ("there are no pictures, is vulkan-extra-layers installed?",)
        return Run(pictures, problems)


@cache
def run_without_vkbasalt(game):
    return take_pictures(Case("without-vkbasalt", game=game), None)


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
    return [f"{option} makes no difference in this case" for option, variant in variants.items() if take_pictures(variant, layer_folder).hashes == hashes]


def check(case, old_layer, new_layer, keeps_pictures):
    """Returns what is wrong"""
    plain = run_without_vkbasalt(case.game)
    old = take_pictures(case, old_layer)
    new = take_pictures(case, new_layer)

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


def compare_pictures(cases, old_layer, new_layer, jobs, keeps_pictures):
    """Returns if everything is the same"""
    shutil.rmtree(RESULTS, ignore_errors=True)
    failed = 0
    with ThreadPoolExecutor(jobs) as pool:
        for case, problems in zip(cases, pool.map(lambda case: check(case, old_layer, new_layer, keeps_pictures), cases)):
            failed += bool(problems)
            print(f"{'FAILED' if problems else 'ok':7}{case.name}", *(f"         {problem}" for problem in problems), sep="\n", flush=True)

    print(f"\n{len(cases) - failed} of {len(cases)} are the same")
    return not failed
