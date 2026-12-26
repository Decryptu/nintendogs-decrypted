from dataclasses import dataclass
from typing import Dict

LOC_BASE_ID = 5400000

CONTEST_TYPES = ("Disc", "Agility", "Obedience")
CONTEST_CLASSES = ("Beginner", "Open", "Expert", "Master", "Championship")
TRICK_NAMES = (
    "Call Dog",
    "Sit",
    "Shake",
    "Lie Down",
    "Roll Over",
    "Spin",
    "Jump",
    "Speak",
    "Play Dead",
    "Beg",
)
TP_MILESTONES = (1000, 2000, 4000, 8000, 14000, 20000)
SHOP_MILESTONES = (
    "First Toy Purchase",
    "First Accessory Purchase",
    "First Record Purchase",
    "Gourmet Food Restock",
    "First Interior Renovation",
    "VIP Kennel Member",
)


@dataclass(frozen=True)
class NintendogsLocationData:
    code: int
    region: str
    category: str


def build_location_table() -> Dict[str, NintendogsLocationData]:
    table: Dict[str, NintendogsLocationData] = {}

    # Contest trophies: 5401000 + type*10 + cls (matches C++ game/gameplay.c offsets)
    for t_idx, ctype in enumerate(CONTEST_TYPES):
        for c_idx, cls in enumerate(CONTEST_CLASSES):
            name = f"{ctype} {cls} Gold"
            code = LOC_BASE_ID + 1000 + t_idx * 10 + c_idx
            table[name] = NintendogsLocationData(code, f"{ctype} Arena", "contest")

    # Walk present boxes: 5402001 .. 5402015
    for i in range(1, 16):
        name = f"Walk Present #{i}"
        table[name] = NintendogsLocationData(LOC_BASE_ID + 2000 + i, "Neighborhood Walk", "walk")

    # Trick mastery: 5403000 .. 5403009
    for idx, trick in enumerate(TRICK_NAMES):
        name = f"Master Trick: {trick}"
        table[name] = NintendogsLocationData(LOC_BASE_ID + 3000 + idx, "Home", "trick")

    # Trainer point milestones: 5404000 .. 5404005
    for idx, tp in enumerate(TP_MILESTONES):
        name = f"Trainer Points: {tp}"
        table[name] = NintendogsLocationData(LOC_BASE_ID + 4000 + idx, "Home", "tp")

    # Shop milestones: 5404100 .. 5404105
    for idx, shop_loc in enumerate(SHOP_MILESTONES):
        table[shop_loc] = NintendogsLocationData(LOC_BASE_ID + 4100 + idx, "Supplies Shop", "shop")

    return table


LOCATION_TABLE: Dict[str, NintendogsLocationData] = build_location_table()
