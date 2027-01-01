"""Runs the test game with a version of vkBasalt."""

import os
import subprocess
import tempfile
from contextlib import contextmanager
from pathlib import Path

from versions import GAME, TESTS

EFFECTS = TESTS / "effects"
TIMEOUT = 60
KEPT_VARIABLES = ("PATH", "VK_ADD_LAYER_PATH", "VK_DRIVER_FILES", "VK_ICD_FILENAMES")


def write_config(path, values):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text("".join(f"{name} = {value}\n" for name, value in values.items()))


def write_shader_folders(path):
    shaders = ["packages/extra/Shaders/Extra", "packages/main/Shaders", "shaders", "shaders/includes"]
    textures = ["packages/extra/Textures/Extra", "packages/main/Textures", "textures"]
    lines = [f"parentDir = {EFFECTS}", *(f"shaderPath = {EFFECTS / folder}" for folder in shaders), *(f"texturePath = {EFFECTS / folder}" for folder in textures)]
    path.write_text("\n".join(lines) + "\n")


def get_effect_source(effect):
    shader = EFFECTS / "shaders" / f"{effect.split('.')[0]}.fx"
    return shader if shader.exists() else effect.split(".")[0]


@contextmanager
def make_home(case):
    """A folder that only exists during one run, with the configs of the case"""
    with tempfile.TemporaryDirectory(prefix="vkbasalt-test-") as folder:
        home = Path(folder)
        values = {name: value.format(effects=EFFECTS) for name, value in case.config.items()}
        sources = {effect: get_effect_source(effect) for effect in case.effects}
        write_config(home / "test.conf", {"effects": ":".join(case.effects)} | sources | values)
        write_config(home / "vkBasalt-overlay/vkBasalt.conf", case.settings)
        write_shader_folders(home / "vkBasalt-overlay/shader_manager.conf")
        yield home


def get_environment(home, layer_folder):
    environment = {name: os.environ[name] for name in KEPT_VARIABLES if name in os.environ}
    environment |= {
        "HOME": home,
        "XDG_CONFIG_HOME": home,
        "XDG_CACHE_HOME": home / "cache",
        "VK_IMPLICIT_LAYER_PATH": layer_folder or home,
        "VKBASALT_CONFIG_FILE": home / "test.conf",
        "VKBASALT_LOG_FILE": home / "log.txt",
    }
    if layer_folder:
        environment["ENABLE_VKBASALT_OVERLAY"] = "1"
    return environment


def find_problems(home, layer_folder, process):
    problems = []
    if process.returncode:
        problems.append(f"the game ended with {process.returncode}: {process.stdout[-300:].strip()}")

    log = home / "log.txt"
    lines = log.read_text(errors="replace").splitlines() if log.exists() else []
    problems += [line for line in lines if line.startswith("vkBasalt err")]
    if layer_folder and not lines:
        problems.append("vkBasalt wasn't loaded")
    return tuple(problems)


def run_game(case, layer_folder, home, *options, **variables):
    """Returns what the game printed, and what went wrong"""
    command = ("nice", "-n19", GAME, *options, *case.game)
    environment = {name: str(value) for name, value in (get_environment(home, layer_folder) | variables).items()}
    try:
        process = subprocess.run(command, env=environment, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=TIMEOUT)
    except subprocess.TimeoutExpired:
        return "", (f"the game didn't end in {TIMEOUT} seconds",)
    return process.stdout, find_problems(home, layer_folder, process)
