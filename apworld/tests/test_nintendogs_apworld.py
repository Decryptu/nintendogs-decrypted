import sys
from pathlib import Path

APWORLD_ROOT = Path(__file__).resolve().parents[1]
if str(APWORLD_ROOT) not in sys.path:
    sys.path.insert(0, str(APWORLD_ROOT))

from nintendogs import generate_solo_seed, options_from_slot_data, verify_beatable
from nintendogs.items import ITEM_TABLE
from nintendogs.locations import LOCATION_TABLE
from nintendogs.options import GoalOption, NintendogsOptions
from nintendogs.rules import is_goal_reached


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


def test_option_clamping_and_tp_goal_ceiling():
    opts = NintendogsOptions(
        goal=GoalOption.TRAINER_POINTS,
        required_trophies=99,
        trainer_points_goal=5000,
        trap_chance=120,
    )
    assert opts.required_trophies == 15
    assert opts.trap_chance == 50
    # 5000 TP rounds up to the 8000 TP milestone (needs 4 permits, not 2)
    assert not is_goal_reached(opts, {"Progressive Disc Permit": 2})
    assert is_goal_reached(opts, {"Progressive Disc Permit": 4})


def test_verify_beatable_rejects_softlock():
    opts = NintendogsOptions(goal=GoalOption.CHAMPIONSHIP_SWEEP)
    # Place every progression item behind Disc Championship Gold so nothing is reachable
    placement = {loc: "Cash Bundle ($250)" for loc in LOCATION_TABLE}
    placement["Disc Championship Gold"] = "Flying Disc"
    assert verify_beatable(opts, placement) is None


def test_options_from_slot_data_roundtrip_and_sanitization():
    opts = options_from_slot_data({
        "goal": "trophy_hunt",
        "required_trophies": 12,
        "trainer_points_goal": 16000,
        "include_walk_boxes": False,
        "include_trick_mastery": True,
        "trap_chance": 25,
        "edition": "chihuahua",
    })
    assert opts.goal == GoalOption.TROPHY_HUNT
    assert opts.required_trophies == 12
    assert opts.trainer_points_goal == 16000
    assert opts.include_walk_boxes is False
    assert opts.include_trick_mastery is True
    assert opts.trap_chance == 25
    assert opts.edition == "chihuahua"

    # Invalid values fall back safely
    fallback = options_from_slot_data({"goal": "invalid", "edition": "unknown", "trap_chance": 999})
    assert fallback.goal == GoalOption.CHAMPIONSHIP_SWEEP
    assert fallback.edition == "dachshund"
    assert fallback.trap_chance == 50
