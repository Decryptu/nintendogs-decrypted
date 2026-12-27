import random
from dataclasses import dataclass
from typing import Any, Dict, List, Optional

from .items import ITEM_TABLE, ItemKind
from .locations import LOCATION_TABLE
from .options import GoalOption, NintendogsOptions
from .rules import can_reach_location, is_goal_reached

GAME_NAME = "Nintendogs"

SUPPORTED_EDITIONS = (
    "dachshund",
    "chihuahua",
    "labrador",
    "shiba",
    "dalmatian",
    "best_friends",
)


@dataclass
class GeneratedSeed:
    seed: int
    options: NintendogsOptions
    placement: Dict[str, str]
    spheres: List[List[str]]


def options_from_slot_data(slot_data: Dict[str, Any]) -> NintendogsOptions:
    raw_goal = str(slot_data.get("goal", GoalOption.CHAMPIONSHIP_SWEEP.value))
    try:
        goal = GoalOption(raw_goal)
    except ValueError:
        goal = GoalOption.CHAMPIONSHIP_SWEEP
    edition = str(slot_data.get("edition", "dachshund"))
    if edition not in SUPPORTED_EDITIONS:
        edition = "dachshund"
    return NintendogsOptions(
        goal=goal,
        required_trophies=int(slot_data.get("required_trophies", 10)),
        trainer_points_goal=int(slot_data.get("trainer_points_goal", 14000)),
        include_walk_boxes=bool(slot_data.get("include_walk_boxes", True)),
        include_trick_mastery=bool(slot_data.get("include_trick_mastery", True)),
        trap_chance=int(slot_data.get("trap_chance", 10)),
        edition=edition,
    )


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
    from BaseClasses import Item, ItemClassification, Location, Region  # type: ignore
    from Options import Choice, DefaultOnToggle, OptionGroup, PerGameCommonOptions, Range  # type: ignore
    from worlds.AutoWorld import WebWorld, World  # type: ignore

    class Goal(Choice):
        """Completion goal for Nintendogs."""
        display_name = "Completion Goal"
        option_championship_sweep = 0
        option_trainer_points = 1
        option_trophy_hunt = 2
        default = 0

    class RequiredTrophies(Range):
        """Number of Gold Contest Trophies required when goal is Trophy Hunt."""
        display_name = "Required Trophies"
        range_start = 3
        range_end = 15
        default = 10

    class TrainerPointsGoal(Range):
        """Trainer Points target required when goal is Trainer Points."""
        display_name = "Trainer Points Goal"
        range_start = 2000
        range_end = 20000
        default = 14000

    class IncludeWalkBoxes(DefaultOnToggle):
        """Include the 15 Neighborhood Walk Present Box checks."""
        display_name = "Include Walk Presents"

    class IncludeTrickMastery(DefaultOnToggle):
        """Include the 10 Trick Mastery checks."""
        display_name = "Include Trick Mastery"

    class TrapChance(Range):
        """Percentage of filler items replaced with Mud Puddle or Flea Traps."""
        display_name = "Trap Chance"
        range_start = 0
        range_end = 50
        default = 10

    class Edition(Choice):
        """Nintendogs DS edition label recorded in slot_data."""
        display_name = "Nintendogs Edition"
        option_dachshund = 0
        option_chihuahua = 1
        option_labrador = 2
        option_shiba = 3
        option_dalmatian = 4
        option_best_friends = 5
        default = 0

    @dataclass
    class NintendogsApOptions(PerGameCommonOptions):
        goal: Goal
        required_trophies: RequiredTrophies
        trainer_points_goal: TrainerPointsGoal
        include_walk_boxes: IncludeWalkBoxes
        include_trick_mastery: IncludeTrickMastery
        trap_chance: TrapChance
        edition: Edition

    class NintendogsWeb(WebWorld):
        theme = "grass"
        option_groups = [
            OptionGroup("Goal", [Goal, RequiredTrophies, TrainerPointsGoal]),
            OptionGroup("Checks & Pool", [IncludeWalkBoxes, IncludeTrickMastery, TrapChance]),
            OptionGroup("Edition", [Edition]),
        ]

    class NintendogsItem(Item):
        game = GAME_NAME

    class NintendogsLocation(Location):
        game = GAME_NAME

    class NintendogsWorld(World):
        game = GAME_NAME
        web = NintendogsWeb()
        options_dataclass = NintendogsApOptions
        options: NintendogsApOptions
        item_name_to_id = {name: data.code for name, data in ITEM_TABLE.items()}
        location_name_to_id = {name: data.code for name, data in LOCATION_TABLE.items()}

        # Universal Tracker support: allows tracking without requiring the player's YAML
        ut_can_gen_without_yaml = True

        def _get_nintendogs_options(self) -> NintendogsOptions:
            # Support Universal Tracker slot_data overrides during passthrough generation
            ut_slot = getattr(self, "_ut_slot_data", None)
            if isinstance(ut_slot, dict):
                return options_from_slot_data(ut_slot)
            opts = getattr(self, "options", None)
            if opts is None:
                return NintendogsOptions()
            goal_map = {
                0: GoalOption.CHAMPIONSHIP_SWEEP,
                1: GoalOption.TRAINER_POINTS,
                2: GoalOption.TROPHY_HUNT,
            }
            ed_idx = int(getattr(opts, "edition", 0))
            ed = SUPPORTED_EDITIONS[ed_idx] if 0 <= ed_idx < len(SUPPORTED_EDITIONS) else "dachshund"
            return NintendogsOptions(
                goal=goal_map.get(int(getattr(opts, "goal", 0)), GoalOption.CHAMPIONSHIP_SWEEP),
                required_trophies=int(getattr(opts, "required_trophies", 10)),
                trainer_points_goal=int(getattr(opts, "trainer_points_goal", 14000)),
                include_walk_boxes=bool(getattr(opts, "include_walk_boxes", True)),
                include_trick_mastery=bool(getattr(opts, "include_trick_mastery", True)),
                trap_chance=int(getattr(opts, "trap_chance", 10)),
                edition=ed,
            )

        def generate_early(self) -> None:
            re_gen = getattr(self.multiworld, "re_gen_passthrough", None)
            if isinstance(re_gen, dict) and GAME_NAME in re_gen:
                self._ut_slot_data = re_gen[GAME_NAME]

        @staticmethod
        def interpret_slot_data(slot_data: Dict[str, Any]) -> Dict[str, Any]:
            return dict(slot_data) if isinstance(slot_data, dict) else {}

        def create_item(self, name: str) -> Item:
            data = ITEM_TABLE[name]
            cls = ItemClassification.filler
            if data.kind == ItemKind.PROGRESSION:
                cls = ItemClassification.progression
            elif data.kind == ItemKind.USEFUL:
                cls = ItemClassification.useful
            elif data.kind == ItemKind.TRAP:
                cls = ItemClassification.trap
            return NintendogsItem(name, cls, data.code, self.player)

        def create_regions(self) -> None:
            opts = self._get_nintendogs_options()
            menu = Region("Menu", self.player, self.multiworld)
            for loc_name in build_active_locations(opts):
                loc = NintendogsLocation(self.player, loc_name, LOCATION_TABLE[loc_name].code, menu)
                menu.locations.append(loc)
            self.multiworld.regions.append(menu)

        def create_items(self) -> None:
            opts = self._get_nintendogs_options()
            locs = build_active_locations(opts)
            pool = build_item_pool(opts, len(locs), self.random)
            self.multiworld.itempool.extend(self.create_item(name) for name in pool)

        def set_rules(self) -> None:
            opts = self._get_nintendogs_options()
            for loc_name in build_active_locations(opts):
                loc = self.multiworld.get_location(loc_name, self.player)
                loc.access_rule = lambda state, ln=loc_name: can_reach_location(
                    ln, {n: state.count(n, self.player) for n in ITEM_TABLE}
                )
            self.multiworld.completion_condition[self.player] = lambda state: is_goal_reached(
                opts, {n: state.count(n, self.player) for n in ITEM_TABLE}
            )

        def fill_slot_data(self) -> Dict[str, Any]:
            opts = self._get_nintendogs_options()
            return {
                "goal": opts.goal.value,
                "required_trophies": opts.required_trophies,
                "trainer_points_goal": opts.trainer_points_goal,
                "include_walk_boxes": opts.include_walk_boxes,
                "include_trick_mastery": opts.include_trick_mastery,
                "trap_chance": opts.trap_chance,
                "edition": opts.edition,
            }
except ImportError:
    NintendogsWorld = None  # Standalone / pytest / Play Solo mode
