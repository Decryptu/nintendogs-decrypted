# Archipelago Multiworld Specification (`nintendogs`)

This document defines the Archipelago randomizer design for **Nintendogs Decrypted** (`nintendogs.apworld` + native C++ client in `ap/`).

## Build Separation

- Vanilla build (`-DNINTENDOGS_AP=OFF`, default): compiles with zero Archipelago dependencies.
- Multiworld + Play Solo build (`-DNINTENDOGS_AP=ON`): defines `NINTENDOGS_AP=1` and links `nintendogs_ap` into the client.

## Goals

| Option Value | Goal | Completion Condition |
| --- | --- | --- |
| `championship_sweep` (default) | Championship Sweep | Earn Gold in **Disc**, **Agility**, and **Obedience** Championship classes |
| `trainer_points` | Master Trainer | Reach the configured Trainer Points target (default `14,000` TP) |
| `trophy_hunt` | Trophy Collector | Earn `required_trophies` Gold trophies across any contests (default `10`) |

## Locations (`5401000`–`5404999`)

- **Contest Trophies (15 locations):** Gold placement in each of the 5 classes (`Beginner`, `Open`, `Expert`, `Master`, `Championship`) across `Disc Competition`, `Agility Trial`, and `Obedience Trial`.
- **Walk Present Boxes (15 locations):** Cumulative `?` present boxes discovered during walks (`Walk Present #1` .. `Walk Present #15`).
- **Trick Mastery (10 locations):** Mastering each of the 10 core voice/fallback tricks (`Call`, `Sit`, `Shake`, `Lie Down`, `Roll Over`, `Spin`, `Jump`, `Speak`, `Play Dead`, `Beg`).
- **Trainer Point Milestones (6 locations):** Reaching `1,000`, `2,000`, `4,000`, `8,000`, `14,000`, and `20,000` Trainer Points.
- **Shop Milestones (6 locations):** Purchasing key supply, toy, accessory, and interior tiers.

## Items (`5400001`–`5400999`)

- **Progression:**
  - `Progressive Disc Permit` (×4) — unlocks Open, Expert, Master, Championship Disc classes
  - `Progressive Agility Permit` (×4) — unlocks Open, Expert, Master, Championship Agility classes
  - `Progressive Obedience Permit` (×4) — unlocks Open, Expert, Master, Championship Obedience classes
  - `Flying Disc` (×1) — required for Disc Competition beyond Beginner
  - `Trick Book` (×2) — unlocks advanced trick mastery logic
- **Useful:**
  - `Breed Unlock` (×14) — unlocks non-starter breeds directly in the Kennel
  - `Interior Style` (×5) — Desktop, Seaside, Outer Space, Urban, Japanese
  - `Music Record` (×5) — collectible vinyl records
  - `Accessory Bundle` (×4) — collars, ribbons, glasses, hats
- **Filler:**
  - `Cash Bundle ($250)` / `Trainer Point Boost (+500 TP)` / `Gourmet Treat Pack`
- **Optional Traps (`trap_chance` 0–50%):**
  - `Mud Puddle Trap` (reduces cleanliness)
  - `Flea Trap` (requires a quick bath/shampoo)

## Logic & Accessibility

- **Beginner Contests**, **Walk Presents #1–#5**, and **Basic Tricks** are always reachable in Sphere 1 (zero progression items required).
- Each higher contest class (`Open` → `Championship`) requires the corresponding number of `Progressive <Type> Permit` items (`1`..`4`).
- `Walk Presents #6–#15` and higher TP milestones require at least 1 progressive permit or `Trick Book` to prevent tedious grinding.

## Native Client & Play Solo

The native C++ client (`ap/ap_client.hpp`, `ap/ap_client.cpp`) supports:
1. **Online Multiworld:** connect to any Archipelago server (`host:port`, `slot`, optional `password`), send/receive `LocationChecks`, `ReceivedItems`, room chat, `!hint`, and display in-game toast notifications.
2. **Play Solo (Offline):** generates a deterministic, logic-verified multiworld-style randomized seed locally in C++ with no server or Python runtime required.
