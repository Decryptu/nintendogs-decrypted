from dataclasses import dataclass
from enum import Enum


class GoalOption(str, Enum):
    CHAMPIONSHIP_SWEEP = "championship_sweep"
    TRAINER_POINTS = "trainer_points"
    TROPHY_HUNT = "trophy_hunt"


@dataclass
class NintendogsOptions:
    goal: GoalOption = GoalOption.CHAMPIONSHIP_SWEEP
    required_trophies: int = 10
    trainer_points_goal: int = 14000
    include_walk_boxes: bool = True
    include_trick_mastery: bool = True
    trap_chance: int = 10
    edition: str = "dachshund"

    def __post_init__(self) -> None:
        self.required_trophies = max(3, min(15, int(self.required_trophies)))
        self.trainer_points_goal = max(1000, min(20000, int(self.trainer_points_goal)))
        self.trap_chance = max(0, min(50, int(self.trap_chance)))
