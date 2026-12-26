import sys
from pathlib import Path

APWORLD_ROOT = Path(__file__).resolve().parents[1]
if str(APWORLD_ROOT) not in sys.path:
    sys.path.insert(0, str(APWORLD_ROOT))

from nintendogs import generate_solo_seed
from nintendogs.items import ITEM_TABLE
from nintendogs.locations import LOCATION_TABLE
from nintendogs.options import GoalOption, NintendogsOptions


def test_unique_ids():
    item_ids = [d.code for d in ITEM_TABLE.values()]
    loc_ids = [d.code for d in LOCATION_TABLE.values()]
    assert len(item_ids) == len(set(item_ids))
    assert len(loc_ids) == len(set(loc_ids))
    assert set(item_ids).isdisjoint(set(loc_ids))
    assert len(LOCATION_TABLE) == 52


def test_beatable_seeds_all_goals():
    for goal in (GoalOption.CHAMPIONSHIP_SWEEP, GoalOption.TRAINER_POINTS, GoalOption.TROPHY_HUNT):
        opts = NintendogsOptions(goal=goal, trap_chance=20)
        gen = generate_solo_seed(seed=12345, options=opts)
        assert len(gen.placement) == 52
        assert len(gen.spheres) >= 2
        assert len(gen.spheres[0]) >= 10  # Healthy Sphere 1


def test_minimal_locations_seed():
    opts = NintendogsOptions(
        goal=GoalOption.TROPHY_HUNT,
        required_trophies=8,
        include_walk_boxes=False,
        include_trick_mastery=False,
        trap_chance=0,
    )
    gen = generate_solo_seed(seed=99, options=opts)
    assert len(gen.placement) == 27  # 15 contests + 6 TP + 6 shop
    assert len(gen.spheres) >= 2
