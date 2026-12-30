"""Builds versions of vkBasalt, and the test game."""

import json
import subprocess
import sys
from pathlib import Path

TESTS = Path(__file__).resolve().parent
ROOT = TESTS.parent
BUILDS = ROOT / "build-tests"
GAME = BUILDS / "game/test-game"

WORKING_TREE = "working-tree"
LAYER = "vkBasalt-overlay.json"

# Without this, a change in one function moves all the others, and that alone makes them up to 5% faster or slower
ALIGNMENT = "-Dcpp_args=-falign-functions=64 -falign-loops=32"


def run_quietly(*command, **options):
    result = subprocess.run(("nice", "-n19", *map(str, command)), capture_output=True, text=True, **options)
    if result.returncode:
        sys.exit(f"{' '.join(map(str, command))} failed:\n{result.stdout[-3000:]}{result.stderr[-3000:]}")
    return result.stdout


def build(source, folder, jobs, *options):
    if not (folder / "build.ninja").exists():
        run_quietly("meson", "setup", folder, source, *options)
    run_quietly("ninja", "-C", folder, "-j", jobs)


def build_game(jobs):
    build(TESTS, GAME.parent, jobs)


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
    build(source, folder, jobs, "--buildtype=release", ALIGNMENT)

    layer = json.loads((folder / "config" / LAYER).read_text())
    layer["layer"]["library_path"] = str(folder / "src" / "libvkbasalt-overlay.so")
    layer_folder = folder / "layer"
    layer_folder.mkdir(exist_ok=True)
    (layer_folder / LAYER).write_text(json.dumps(layer))
    return layer_folder
