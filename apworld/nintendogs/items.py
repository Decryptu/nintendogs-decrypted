from dataclasses import dataclass
from enum import IntEnum
from typing import Dict


class ItemKind(IntEnum):
    FILLER = 0
    PROGRESSION = 1
    USEFUL = 2
    TRAP = 3


@dataclass(frozen=True)
class NintendogsItemData:
    code: int
    kind: ItemKind
    count: int = 1


ITEM_BASE_ID = 5400000

ITEM_TABLE: Dict[str, NintendogsItemData] = {
    # Progression
    "Progressive Disc Permit": NintendogsItemData(ITEM_BASE_ID + 1, ItemKind.PROGRESSION, 4),
    "Progressive Agility Permit": NintendogsItemData(ITEM_BASE_ID + 2, ItemKind.PROGRESSION, 4),
    "Progressive Obedience Permit": NintendogsItemData(ITEM_BASE_ID + 3, ItemKind.PROGRESSION, 4),
    "Flying Disc": NintendogsItemData(ITEM_BASE_ID + 4, ItemKind.PROGRESSION, 1),
    "Trick Book": NintendogsItemData(ITEM_BASE_ID + 5, ItemKind.PROGRESSION, 2),
    # Useful
    "Breed Unlock": NintendogsItemData(ITEM_BASE_ID + 10, ItemKind.USEFUL, 14),
    "Interior Style": NintendogsItemData(ITEM_BASE_ID + 11, ItemKind.USEFUL, 5),
    "Music Record": NintendogsItemData(ITEM_BASE_ID + 12, ItemKind.USEFUL, 5),
    "Accessory Bundle": NintendogsItemData(ITEM_BASE_ID + 13, ItemKind.USEFUL, 4),
    # Filler
    "Cash Bundle ($250)": NintendogsItemData(ITEM_BASE_ID + 20, ItemKind.FILLER, 1),
    "Trainer Point Boost (+500 TP)": NintendogsItemData(ITEM_BASE_ID + 21, ItemKind.FILLER, 1),
    "Gourmet Treat Pack": NintendogsItemData(ITEM_BASE_ID + 22, ItemKind.FILLER, 1),
    # Traps
    "Mud Puddle Trap": NintendogsItemData(ITEM_BASE_ID + 30, ItemKind.TRAP, 0),
    "Flea Trap": NintendogsItemData(ITEM_BASE_ID + 31, ItemKind.TRAP, 0),
}
