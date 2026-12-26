from typing import Mapping

from .locations import CONTEST_CLASSES, CONTEST_TYPES, LOCATION_TABLE, TP_MILESTONES
from .options import GoalOption, NintendogsOptions


def can_reach_location(loc_name: str, items: Mapping[str, int]) -> bool:
    if loc_name not in LOCATION_TABLE:
        return False

    # Contests
    for ctype in CONTEST_TYPES:
        for c_idx, cls in enumerate(CONTEST_CLASSES):
            if loc_name == f"{ctype} {cls} Gold":
                if c_idx == 0:
                    return True
                permit = f"Progressive {ctype} Permit"
                has_permit = items.get(permit, 0) >= c_idx
                if ctype == "Disc":
                    return has_permit and items.get("Flying Disc", 0) >= 1
                return has_permit

    # Walk boxes: 1..5 always reachable; 6..15 require at least 1 permit or trick book
    if loc_name.startswith("Walk Present #"):
        num = int(loc_name.split("#")[1])
        if num <= 5:
            return True
        total_prog = (
            items.get("Progressive Disc Permit", 0)
            + items.get("Progressive Agility Permit", 0)
            + items.get("Progressive Obedience Permit", 0)
            + items.get("Trick Book", 0)
        )
        return total_prog >= (1 if num <= 10 else 2)

    # Tricks: first 5 basic tricks always reachable; advanced 5 require Trick Book
    if loc_name.startswith("Master Trick: "):
        basic = {"Call Dog", "Sit", "Shake", "Lie Down", "Roll Over"}
        trick = loc_name.split(": ", 1)[1]
        if trick in basic:
            return True
        return items.get("Trick Book", 0) >= 1

    # Trainer point milestones
    if loc_name.startswith("Trainer Points: "):
        tp = int(loc_name.split(": ", 1)[1])
        permits = (
            items.get("Progressive Disc Permit", 0)
            + items.get("Progressive Agility Permit", 0)
            + items.get("Progressive Obedience Permit", 0)
        )
        if tp <= 2000:
            return True
        if tp <= 4000:
            return permits >= 2
        if tp <= 8000:
            return permits >= 4
        if tp <= 14000:
            return permits >= 6
        return permits >= 9

    # Shop milestones are always reachable once earning cash from walks/beginner contests
    return True


def is_goal_reached(options: NintendogsOptions, items: Mapping[str, int]) -> bool:
    if options.goal == GoalOption.CHAMPIONSHIP_SWEEP:
        return (
            can_reach_location("Disc Championship Gold", items)
            and can_reach_location("Agility Championship Gold", items)
            and can_reach_location("Obedience Championship Gold", items)
        )
    if options.goal == GoalOption.TRAINER_POINTS:
        target = next((v for v in TP_MILESTONES if v >= options.trainer_points_goal), TP_MILESTONES[-1])
        return can_reach_location(f"Trainer Points: {target}", items)
    if options.goal == GoalOption.TROPHY_HUNT:
        reachable_trophies = sum(
            1
            for ctype in CONTEST_TYPES
            for cls in CONTEST_CLASSES
            if can_reach_location(f"{ctype} {cls} Gold", items)
        )
        return reachable_trophies >= options.required_trophies
    return False
