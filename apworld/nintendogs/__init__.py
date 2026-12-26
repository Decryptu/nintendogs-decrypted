import random
from dataclasses import dataclass
from typing import Dict, List, Optional

from .items import ITEM_TABLE, ItemKind
from .locations import LOCATION_TABLE
from .options import GoalOption, NintendogsOptions
from .rules import can_reach_location, is_goal_reached

GAME_NAME = "Nintendogs"


@dataclass
class GeneratedSeed:
    seed: int
    options: NintendogsOptions
    placement: Dict[str, str]
    spheres: List[List[str]]


def build_active_locations(options: NintendogsOptions) -> List[str]:
    locs: List[str] = []
    for name, data in LOCATION_TABLE.items():
        if data.category == "walk" and not options.include_walk_boxes:
            continue
        if data.category == "trick" and not options.include_trick_mastery:
            continue
        locs.append(name)
    return locs


def build_item_pool(options: NintendogsOptions, target_count: int, rng: random.Random) -> List[str]:
    pool: List[str] = []
    for name, data in ITEM_TABLE.items():
        if data.kind in (ItemKind.PROGRESSION, ItemKind.USEFUL):
            pool.extend([name] * data.count)

    # Trim useful items only if a minimal location setting has fewer locations
    if len(pool) > target_count:
        prog = [x for x in pool if ITEM_TABLE[x].kind == ItemKind.PROGRESSION]
        useful = [x for x in pool if ITEM_TABLE[x].kind == ItemKind.USEFUL]
        pool = prog + useful[: max(0, target_count - len(prog))]

    filler_choices = [n for n, d in ITEM_TABLE.items() if d.kind == ItemKind.FILLER]
    trap_choices = [n for n, d in ITEM_TABLE.items() if d.kind == ItemKind.TRAP]

    while len(pool) < target_count:
        if options.trap_chance > 0 and rng.randint(1, 100) <= options.trap_chance:
            pool.append(rng.choice(trap_choices))
        else:
            pool.append(rng.choice(filler_choices))
    return pool


def verify_beatable(options: NintendogsOptions, placement: Dict[str, str]) -> Optional[List[List[str]]]:
    collected: Dict[str, int] = {}
    checked = set()
    spheres: List[List[str]] = []

    while True:
        sphere: List[str] = []
        for loc_name in placement:
            if loc_name in checked:
                continue
            if can_reach_location(loc_name, collected):
                sphere.append(loc_name)
        if not sphere:
            break
        spheres.append(sphere)
        for loc_name in sphere:
            checked.add(loc_name)
            item = placement[loc_name]
            collected[item] = collected.get(item, 0) + 1

    if not is_goal_reached(options, collected):
        return None
    if len(checked) != len(placement):
        return None
    return spheres


def generate_solo_seed(seed: int, options: Optional[NintendogsOptions] = None) -> GeneratedSeed:
    opts = options or NintendogsOptions()
    rng = random.Random(seed)
    locs = build_active_locations(opts)
    pool = build_item_pool(opts, len(locs), rng)

    for _attempt in range(256):
        shuffled_items = list(pool)
        rng.shuffle(shuffled_items)
        placement = dict(zip(locs, shuffled_items))
        spheres = verify_beatable(opts, placement)
        if spheres is not None:
            return GeneratedSeed(seed=seed, options=opts, placement=placement, spheres=spheres)

    raise RuntimeError(f"Failed to generate a beatable Nintendogs seed for seed={seed}")


# Optional Archipelago AutoWorld hook when loaded inside an Archipelago installation.
try:
    from worlds.AutoWorld import WebWorld, World  # type: ignore

    class NintendogsWeb(WebWorld):
        theme = "grass"

    class NintendogsWorld(World):
        game = GAME_NAME
        web = NintendogsWeb()
        item_name_to_id = {name: data.code for name, data in ITEM_TABLE.items()}
        location_name_to_id = {name: data.code for name, data in LOCATION_TABLE.items()}
except ImportError:
    NintendogsWorld = None  # Standalone / pytest / Play Solo mode
