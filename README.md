# Nintendogs Decrypted

A standalone native PC port of **Nintendogs (Nintendo DS, 2005)** with native **16:9 / 21:9 widescreen**, **60 FPS** presentation, **PC microphone + No-Mic voice fallback**, and **Archipelago** multiworld randomizer (`nintendogs.apworld` + native C++ client + **Play Solo**) built in.

- **No emulator required:** compiled natively in C11 / C++20 with clean-room Nitro SDK shims, DS 2D (`G2_*`) and 3D (`G3_*` / `NSBMD` / `NSBCA`) renderers, `SDAT` (`SWAR`/`SWAV` + `SSEQ`) audio, and OpenGL presentation.
- **Bring your own ROM:** this repository contains no retail game assets or ROMs. Place your legally dumped Nintendo DS ROM in `assets/nintendogs-dachshund-usa.nds` (gitignored). Multi-edition detection supports *Dachshund & Friends*, *Chihuahua & Friends*, *Lab & Friends*, *Shiba & Friends*, *Dalmatian & Friends*, and *Best Friends*.

## Features

- **Native 16:9 / 21:9 Widescreen & Flexible Dual-Screen Layouts:** 16:9 Main + Picture-in-Picture, Classic Stacked, and Side-by-Side (`--layout pip|stacked|side` or press `Q` in-game).
- **Real Retail 2D, 3D & Audio Decoding:** Loads `NARC` / LZ77 / RLE / Huffman, `NCLR`/`NCGR`/`NSCR` 2D backgrounds, 30-bone skinned `NSBMD` (`MDL0` + `TEX0`) dog/room/toy/accessory models across all 20 breeds & 8 interiors, `NSBCA` animations, and `SDAT` `SWAR`/`SWAV` SFX + `SSEQ` background music.
- **60 FPS Presentation & QoL:** Decoupled 60 FPS rendering over 30 Hz simulation, live PC microphone capture (`waveIn`) + 10-command **No-Mic Voice Trick Picker**, RTC time-skip, persistent `nintendogs.ini`, and checksummed Nitro `CARD` saves with rolling backups.
- **Built-in Archipelago Multiworld & Play Solo (`-DNINTENDOGS_AP=ON`):** Live WinHTTP WebSocket client (`--ap-connect host:port slot [pass]`), offline deterministic **Play Solo** (`--ap-solo [seed]`), live in-game HUD tracker & item toasts, `nintendogs.apworld`, and static Player Hub in [`site/`](site/index.html).

## Building

```bash
# Vanilla native port (zero Archipelago dependencies)
cmake -S . -B build -G Ninja
cmake --build build
ctest --test-dir build --output-on-failure

# Archipelago Multiworld + Play Solo build
cmake -S . -B build-ap -G Ninja -DNINTENDOGS_AP=ON
cmake --build build-ap
ctest --test-dir build-ap --output-on-failure

# Archipelago world unit tests & clean release packager
pytest apworld/tests -v
python tools/package_release.py
```

## Running

```bash
# Launch with assets/nintendogs-dachshund-usa.nds
./build/platform/app/nintendogs_native

# Launch Archipelago Play Solo (offline randomized seed)
./build-ap/platform/app/nintendogs_native --ap-solo 12345

# Connect to a live Archipelago multiworld room
./build-ap/platform/app/nintendogs_native --ap-connect archipelago.gg:38281 Trainer1

# Inspect NitroFS files inside your ROM
./build/platform/app/nintendogs_native --list-fs /DogArc
```

### Controls
- **Mouse Click / Drag:** Pet puppy, scrub in Bath Room, select menu items, time Contest meter
- **`Enter` / `Z`:** Confirm / Feed & Water / Compete
- **`X`:** Back / Brush & Wash
- **`A`:** Throw 3D Tennis Ball
- **`S`:** Trigger No-Mic Voice Trick
- **`Arrow Keys`:** Orbit 3D camera (Left/Right), switch unlocked breeds or menu items (Up/Down)
- **`W`:** Go for a Walk in the Park
- **`Q`:** Cycle Screen Layout (`16:9 PiP` / `Stacked` / `Side-by-Side`)
- **`Backspace` (`SELECT`):** Open in-game **PC Options / QoL / RTC / Dog Accessories / No-Mic Trick Picker** overlay

## Documentation & License

- [ROADMAP.md](ROADMAP.md) — milestone progress (M0–M6 complete)
- [DEVELOPMENT.md](DEVELOPMENT.md) — coding standards, Nintendo IP rules, and reference repo setup
- [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) & [docs/ARCHIPELAGO.md](docs/ARCHIPELAGO.md) — technical architecture & randomizer spec

MIT — see [LICENSE](LICENSE). Independent clean-room porting effort; not affiliated with or endorsed by Nintendo.
