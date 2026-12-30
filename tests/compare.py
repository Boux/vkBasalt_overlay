#!/usr/bin/env python3
"""Runs the test game with two versions of vkBasalt and compares the pictures or the speed. See README.md."""

import argparse
import sys

from cases import CASES, SPEED_CASES
from pictures import compare_pictures
from speed import compare_speed
from versions import WORKING_TREE, build_game, build_version


def read_arguments():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("old", nargs="?", default="develop", help="a branch, tag or commit (default: develop)")
    parser.add_argument("new", nargs="?", default=WORKING_TREE, help="the same, or by default what's in the working tree")
    parser.add_argument("--only", default="", help="only the cases with this in their name")
    parser.add_argument("--speed", action="store_true", help="measure which version is faster, instead of comparing pictures")
    parser.add_argument("--pictures", action="store_true", help="save a picture of every case, not only of those that are different")
    parser.add_argument("--jobs", type=int, default=4, help="how many compilers or games run at the same time (default: 4)")
    return parser.parse_args()


def main():
    arguments = read_arguments()
    all_cases = SPEED_CASES if arguments.speed and not arguments.only else CASES
    cases = [case for case in all_cases if arguments.only in case.name]
    if not cases:
        sys.exit(f"no case has \"{arguments.only}\" in its name")

    build_game(arguments.jobs)
    old_layer, new_layer = (build_version(version, arguments.jobs) for version in (arguments.old, arguments.new))
    if arguments.speed:
        return compare_speed(cases, old_layer, new_layer)
    return compare_pictures(cases, old_layer, new_layer, arguments.jobs, arguments.pictures)


if __name__ == "__main__":
    sys.exit(0 if main() else 1)
