"""Measures which of two versions is faster."""

from dataclasses import dataclass
from statistics import median

from runs import make_home, run_game

ROUNDS = 8
AGREEING_ROUNDS = 6
WARM_UP = "--frames=200"
MEASURE = "--measure=300"


class GameFailed(Exception):
    pass


@dataclass(frozen=True)
class Unit:
    name: str
    smallest_change: float
    worse: str
    better: str


TIME = Unit("ms", 0.02, "SLOWER", "faster")
CYCLES = Unit("million cycles", 0.1, "MORE", "fewer")  # The same code can take 7% more when it's at another place in memory
INSTRUCTIONS = Unit("million instructions", 0.005, "MORE", "fewer")


def get_units(case):
    return (CYCLES, INSTRUCTIONS) if case.is_limited_by_cpu else (TIME,)


def measure(case, layer_folder):
    with make_home(case) as home:
        output, problems = run_game(case, layer_folder, home, WARM_UP, MEASURE)
    if problems:
        raise GameFailed("\n".join(problems))
    return dict(zip((TIME, CYCLES, INSTRUCTIONS), map(float, output.split())))


def measure_round(case, old_layer, new_layer, starts_with_new):
    """Computers get slower when they're warm, so the versions take turns at going first"""
    if starts_with_new:
        new = measure(case, new_layer)
        return measure(case, old_layer), new
    return measure(case, old_layer), measure(case, new_layer)


def measure_rounds(case, old_layer, new_layer):
    return [measure_round(case, old_layer, new_layer, number % 2) for number in range(ROUNDS)]


def get_changes(rounds, unit):
    return [new[unit] / old[unit] - 1 for old, new in rounds]


def find_change(rounds, unit):
    """0.05 is 5% worse, 0 means that it's too small to be sure"""
    changes = get_changes(rounds, unit)
    change = median(changes)
    agreeing = sum(other * change > 0 for other in changes)
    return change if abs(change) >= unit.smallest_change and agreeing >= AGREEING_ROUNDS else 0


def find_confirmed_change(rounds, again, unit):
    is_confirmed = find_change(rounds, unit) * find_change(again, unit) > 0
    return median(get_changes(rounds + again, unit)) if is_confirmed else 0


def describe(rounds, unit, change):
    old = median(old[unit] for old, _ in rounds)
    if not change:
        return f"{old:.3f} {unit.name}, the same"
    return f"{old:.3f} → {old * (1 + change):.3f} {unit.name}, {abs(change):.1%} {unit.worse if change > 0 else unit.better}"


def compare(case, old_layer, new_layer):
    """Returns if the new version isn't worse"""
    units = get_units(case)
    rounds = measure_rounds(case, old_layer, new_layer)
    is_different = any(find_change(rounds, unit) for unit in units)
    again = measure_rounds(case, old_layer, new_layer) if is_different else []
    changes = {unit: find_confirmed_change(rounds, again, unit) if again else 0 for unit in units}

    for name, unit in zip((case.name, ""), units):
        print(f"  {name:28}{describe(rounds + again, unit, changes[unit])}", flush=True)
    return max(changes.values()) <= 0


def try_to_compare(case, old_layer, new_layer):
    try:
        return compare(case, old_layer, new_layer)
    except GameFailed as problems:
        print(f"  {case.name:28}FAILED: {problems}", flush=True)
        return False


def compare_speed(cases, old_layer, new_layer):
    """Returns if nothing failed or got worse"""
    groups = {
        "Time per frame": [case for case in cases if not case.is_limited_by_cpu],
        "CPU work per frame, with thousands of draws": [case for case in cases if case.is_limited_by_cpu],
    }
    results = []
    for title, group in groups.items():
        if group:
            print(f"\n{title}")
        results += [try_to_compare(case, old_layer, new_layer) for case in group]
    return all(results)
