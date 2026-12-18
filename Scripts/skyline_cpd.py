"""
Oxi - Skyline building CPD populator
Assigns each skyline building a type (glass tower / concrete office / brick walk-up /
limestone), picked mostly by relative height, and writes wall + window CPD to match.

Run from the Unreal editor:  Tools > Execute Python Script  (or `py "path/skyline_cpd.py"`)

- Acts on the SELECTED actors, or on every actor in the level if nothing is selected.
- Only touches StaticMeshActors using an MI_SkylineBuilding* instance (or M_SkylineBuilding* material).
- Skips actors tagged KeepCPD (for hand-tuned hero buildings).
- Deterministic: same actor label + SEED_SALT -> same result. Change SEED_SALT to reroll.
- Undoable (one transaction). Set DRY_RUN = True to just print what it would do.

Leaves alone: Brick A (3), Bay Width (9), Top/Bottom/Side Margin (12-14), Floor Height (15).
Those are tuned to each mesh's scale.
"""

import random
import zlib
import unreal

DRY_RUN = False
SEED_SALT = "oxi-1"               # change to reroll the whole city
# Matches the material instance or its parent material by name prefix
MATERIAL_PREFIXES = ("MI_SkylineBuilding", "M_SkylineBuilding")
SKIP_TAG = "KeepCPD"

# CPD indices
BRICK_R, BRICK_G, BRICK_B = 0, 1, 2
WIN_R, WIN_G, WIN_B, WIN_EMISSIVE = 4, 5, 6, 7
RIBBON, GLASS_V, GLASS_H = 8, 10, 11
LIT_PERCENT = 16

# Window tones (linear)
WARM   = (1.00, 0.45, 0.12)   # tungsten
SOFT   = (1.00, 0.80, 0.55)   # warm white
FLUOR  = (0.70, 0.85, 1.00)   # office fluorescent
COOL   = (0.90, 0.95, 1.00)   # LED white

# Per-tone brightness. Whites read much hotter than warm tones at the same
# emissive value, so they're scaled down. Tweak these to rebalance.
# Per-building wall brightness spread. Wider = more contrast between neighbors.
WALL_VALUE_RANGE = (0.65, 1.35)

TONE_GAIN = {WARM: 1.00, SOFT: 0.75, FLUOR: 0.50, COOL: 0.30}

# Building types. Colors are linear (CPD feeds Base Color directly).
TYPES = {
    "glass": dict(
        wall=(0.015, 0.018, 0.025),
        windows=[(FLUOR, 4), (COOL, 4), (SOFT, 2)],
        emissive=(1.5, 3.0), lit=(0.45, 0.70),
        glass_v=(0.75, 0.90), glass_h=(0.85, 0.95), ribbon_chance=0.15),
    "concrete": dict(
        wall=(0.090, 0.090, 0.100),
        windows=[(FLUOR, 5), (SOFT, 3), (WARM, 2)],
        emissive=(1.5, 3.0), lit=(0.35, 0.60),
        glass_v=(0.50, 0.65), glass_h=(0.60, 0.75), ribbon_chance=0.15),
    "brick": dict(
        wall=(0.110, 0.050, 0.030),
        windows=[(WARM, 6), (SOFT, 3), (FLUOR, 1)],
        emissive=(1.2, 2.5), lit=(0.25, 0.50),
        glass_v=(0.40, 0.55), glass_h=(0.35, 0.50), ribbon_chance=0.0),
    "limestone": dict(
        wall=(0.300, 0.250, 0.180),
        windows=[(SOFT, 5), (WARM, 4), (FLUOR, 1)],
        emissive=(1.5, 2.8), lit=(0.30, 0.55),
        glass_v=(0.50, 0.60), glass_h=(0.45, 0.60), ribbon_chance=0.0),
}

# Type weights by height percentile (0 = shortest, 1 = tallest)
def type_weights(pct):
    if pct > 0.75:
        return {"glass": 60, "concrete": 30, "limestone": 10}
    if pct > 0.40:
        return {"concrete": 45, "limestone": 30, "glass": 15, "brick": 10}
    return {"brick": 50, "limestone": 25, "concrete": 25}


def weighted_pick(rng, items):
    """items: list of (value, weight) or dict value->weight"""
    if isinstance(items, dict):
        items = list(items.items())
    total = sum(w for _, w in items)
    r = rng.uniform(0, total)
    for value, w in items:
        r -= w
        if r <= 0:
            return value
    return items[-1][0]


def jitter_color(rng, rgb, value_range=(0.85, 1.15), hue=0.05):
    v = rng.uniform(*value_range)
    return tuple(max(0.0, c * v * rng.uniform(1.0 - hue, 1.0 + hue)) for c in rgb)


def is_skyline_building(actor):
    if not isinstance(actor, unreal.StaticMeshActor):
        return False
    comp = actor.static_mesh_component
    for mat in comp.get_materials():
        if not mat:
            continue
        names = [mat.get_name()]
        base = mat.get_base_material()
        if base:
            names.append(base.get_name())
        if any(n.startswith(MATERIAL_PREFIXES) for n in names):
            return True
    return False


def has_tag(actor, tag):
    return any(str(t) == tag for t in actor.tags)


def main():
    eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    actors = eas.get_selected_level_actors() or eas.get_all_level_actors()
    buildings = [a for a in actors if is_skyline_building(a) and not has_tag(a, SKIP_TAG)]
    if not buildings:
        unreal.log_warning("skyline_cpd: no skyline buildings found")
        return

    # Rank by world height so type choice is relative to this skyline
    heights = {}
    for a in buildings:
        _origin, extent = a.get_actor_bounds(False)
        heights[a] = extent.z * 2.0
    ranked = sorted(buildings, key=lambda a: heights[a])
    pct = {a: (i / max(1, len(ranked) - 1)) for i, a in enumerate(ranked)}

    with unreal.ScopedEditorTransaction("Populate skyline CPD"):
        for a in buildings:
            label = a.get_actor_label()
            rng = random.Random(zlib.crc32(f"{SEED_SALT}:{label}".encode()))

            tname = weighted_pick(rng, type_weights(pct[a]))
            t = TYPES[tname]

            wall = jitter_color(rng, t["wall"], WALL_VALUE_RANGE)
            tone = weighted_pick(rng, t["windows"])
            win = jitter_color(rng, tone, (0.95, 1.05), 0.03)
            win = tuple(c * TONE_GAIN[tone] for c in win)
            values = {
                BRICK_R: wall[0], BRICK_G: wall[1], BRICK_B: wall[2],
                WIN_R: win[0], WIN_G: win[1], WIN_B: win[2],
                WIN_EMISSIVE: rng.uniform(*t["emissive"]),
                RIBBON: 1.0 if rng.random() < t["ribbon_chance"] else 0.0,
                GLASS_V: rng.uniform(*t["glass_v"]),
                GLASS_H: rng.uniform(*t["glass_h"]),
                LIT_PERCENT: rng.uniform(*t["lit"]),
            }

            unreal.log(f"skyline_cpd: {label:32s} h%={pct[a]:.2f}  {tname:9s} "
                       f"wall=({wall[0]:.3f},{wall[1]:.3f},{wall[2]:.3f}) "
                       f"lit={values[LIT_PERCENT]:.2f} emis={values[WIN_EMISSIVE]:.1f}")
            if DRY_RUN:
                continue

            comp = a.static_mesh_component
            comp.modify()
            for idx, val in values.items():
                comp.set_default_custom_primitive_data_float(idx, float(val))

    unreal.log(f"skyline_cpd: {'previewed' if DRY_RUN else 'updated'} {len(buildings)} buildings")


main()
