# Roadmap

Ordered milestones, current status, and standing scope decisions for **Nintendogs Decrypted**. Keep this file updated as each milestone or task completes so any contributor can immediately see what comes next.

## Goal

A standalone native PC port of **Nintendogs (NDS)** — starting with **Dachshund & Friends (USA, `ADGE`)** — with **native 16:9 widescreen**, **60 FPS**, **PC microphone + voice-command fallback**, and **Archipelago multiworld** (`nintendogs.apworld` + built-in native client + Play Solo) pre-integrated.

## Current Status

- **Completed:**
  - **M0 — Repository scaffold & references:** repo layout, CMake scaffold (`-DNINTENDOGS_AP=ON/OFF`), human-only metadata hooks (`.githooks/`, `tools/check_public_metadata.py`), architecture & reference docs, and `tools/fetch_references.py` for local reference clones (`liolu/nintendogs`, `RetroPortingToolKit/ndsrecomp`, `pruefsumme/widemelon`).
- **Next up (start here):**
  - **M1.1 — Audit `references/liolu-nintendogs` (`ADGE`):** map entry point (`NitroMain`), Nitro SDK headers/APIs actually called by the game, overlay layout, and which subsystems are already matched vs. still assembly/unmatched.

---

## Milestones

### M1 — Decomp Audit, ROM Loader & Boot Harness
- [ ] **M1.1** Audit `references/liolu-nintendogs` (`ADGE`): list every Nitro SDK symbol (`OS_*`, `GX_*`, `G3_*`, `G2_*`, `FS_*`, `TP_*`, `MIC_*`, `SND_*`, `RTC_*`, `CARD_*`, `MI_*`, `FX_*`, `MATH_*`) called by matched code, identify the main loop (`NitroMain` / VBlank), and catalog remaining unmatched functions.
- [ ] **M1.2** Implement a clean C/C++ `.nds` ROM container & NitroFS (`FS_*`) reader in `platform/fs/` (reads directly from a user-supplied `assets/*.nds` dump without extracting copyrighted files into the repo), with unit tests in `tests/`.
- [ ] **M1.3** Stand up the minimal PC application shell in `platform/` (SDL3/SDL2 window, OpenGL/Vulkan context, mouse/touch input, keyboard, audio device, timer/RTC) and wire it into `CMakeLists.txt`.
- [ ] **M1.4** Implement the first tier of Nitro SDK PC shims (`include/nitro/` + `platform/nitro/`): `OS` threads/ticks/heaps/locks, `MI` memory/DMA/decompression (LZ77/RLE/Huffman), `FX`/`MATH` fixed-point math, `FS` filesystem, `CARD` save storage, `RTC` clock.

### M2 — Unmatched Code Bridge & Game Logic Compilation
- [ ] **M2.1** Decide and implement the strategy for the ~41.5% unmatched functions in `ADGE`:
  - Prefer decompiling high-leverage engine/main-loop/camera/gameplay functions directly to portable C (and contributing matches upstream where helpful).
  - For bulk unmatched routines, evaluate AOT C lifting via `references/ndsrecomp` or targeted C reimplementation so the entire `ADGE` binary compiles natively as C/C++.
- [ ] **M2.2** Compile `game/` against `include/nitro/` on x64 Windows/Linux/macOS (resolving 32-bit pointer assumptions, struct packing/alignment, endianness, and overlay loading).
- [ ] **M2.3** Reach first boot: `NitroMain` executes, initializes heaps/NitroFS, and enters the title/boot state machine without crashing.

### M3 — DS 3D GX + 2D Graphics, Audio, Touch & Mic
- [ ] **M3.1** Implement DS 2D engine (`G2_*`, BG layers, OAM sprites, palettes, affine transforms) and dual-screen compositor (configurable side-by-side, stacked, and 16:9 main + PiP layouts).
- [ ] **M3.2** Implement DS 3D Geometry Engine (`G3_*` / `GX_*` command list, matrix stack, lighting, toon/shadow, NSBMD/NSBTX textures) on OpenGL/Vulkan with high-resolution internal rendering.
- [ ] **M3.3** Implement DS audio (`SND_*` / SDAT sequences, waves, streams) and PC microphone capture (`MIC_*`) plus an optional **no-mic button/menu fallback** for calling dogs and performing tricks.
- [ ] **M3.4** Reach fully playable vanilla loop: adopt a puppy, name it, pet/feed/groom/play with toys, go on walks, enter contests, and save/reload cleanly.

### M4 — Native 16:9 Widescreen & 60 FPS Enhancements
- [ ] **M4.1** Native 16:9 / ultrawide 3D viewport expansion (using `references/widemelon` as a reference for projection & frustum handling) with un-stretched 2D HUD and corrected touch-to-3D raycasting for petting and toys.
- [ ] **M4.2** 60 FPS mode: audit VBlank pacing and 30 Hz-coupled animations/physics in `game/`, then implement clean 60 FPS rendering (frame interpolation or native 60 Hz tick scaling) without speeding up gameplay or breaking timers.
- [ ] **M4.3** Quality-of-life options: configurable RTC time-skip / fast-forward, automatic rolling save backups, screen filters, and remappable controls.

### M5 — Archipelago Multiworld Integration (`nintendogs.apworld` + Native Client)
- [ ] **M5.1** Design the Archipelago randomizer spec (`docs/ARCHIPELAGO.md`):
  - **Locations:** contest trophies (Disc, Agility, Obedience — Beginner through Championship), walk presents/trash finds, breed unlocks, trainer point milestones, shop milestones, trick mastery.
  - **Items:** progressive items/toys/accessories/records/interior styles, breed unlocks, cash/trainer point bundles, progressive contest permits, optional traps.
  - **Goals:** Championship sweeps, Trainer Points target, or collection goals.
- [ ] **M5.2** Build `apworld/nintendogs/` with logic, options, YAML templates, and `pytest` suite.
- [ ] **M5.3** Integrate the native C++ Archipelago client under `ap/` (`-DNINTENDOGS_AP=ON`): in-game connection setup, room chat, `!hint`, item receipt notifications, location hooks directly in `game/`, and **Play Solo** offline seed generation.

### M6 — Packaging, Multi-Edition Support & Player Hub
- [ ] **M6.1** Cross-platform CI builds and GitHub Releases (Windows, Linux, macOS, Steam Deck).
- [ ] **M6.2** Support additional DS editions (*Chihuahua*, *Labrador*, *Shiba*, *Dalmatian*, *Best Friends*) via unified ROM detection / asset descriptors.
- [ ] **M6.3** GitHub Pages player hub in `site/` (setup checklist, YAML builder, tracker).

---

## Standing Decisions

- **Primary target first:** *Nintendogs: Dachshund & Friends* (USA, `ADGE`) because `liolu/nintendogs` has 58.54% code and 100% data matched for `ADGE`. Other DS editions share nearly all code and will be added after `ADGE` is playable.
- **No Nintendo IP in Git:** never commit `.nds` ROMs, BIOS dumps, extracted NARC/NSBMD/SDAT files, or copyrighted Nintendo SDK headers. Everything in `include/nitro/` must be a clean-room PC shim.
- **Build separation:** keep Archipelago integration behind `-DNINTENDOGS_AP=ON` (mirroring `ctr-decrypted`'s `-DCTR_AP=ON`) so the vanilla native port always builds cleanly on its own.
- **Reference repos stay local:** keep upstream clones (`liolu/nintendogs`, `ndsrecomp`, `widemelon`) in gitignored `references/`, fetched via `python tools/fetch_references.py`.
- **Not planned (for now):** 3DS *Nintendogs + Cats* port (separate engine/hardware), DS Bark Mode wireless ad-hoc netplay (Archipelago multiworld replaces social interaction).
