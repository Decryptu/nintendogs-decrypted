# Roadmap

Ordered milestones, current status, and standing scope decisions for **Nintendogs Decrypted**. Keep this file updated as each milestone or task completes so any contributor can immediately see what comes next.

## Goal

A standalone native PC port of **Nintendogs (NDS)** — starting with **Dachshund & Friends (USA, `ADGE`)** — with **native 16:9 widescreen**, **60 FPS**, **PC microphone + voice-command fallback**, and **Archipelago multiworld** (`nintendogs.apworld` + built-in native client + Play Solo) pre-integrated.

## Current Status

- **Completed:**
  - **M0 — Repository scaffold & references:** repo layout, CMake scaffold (`-DNINTENDOGS_AP=ON/OFF`), human-only metadata hooks (`.githooks/`, `tools/check_public_metadata.py`), architecture & reference docs, and `tools/fetch_references.py` for local reference clones (`liolu/nintendogs`, `RetroPortingToolKit/ndsrecomp`, `pruefsumme/widemelon`).
  - **M1 — Decomp Audit, ROM Loader, Platform Shell & Tier-1 Nitro SDK Shims:**
    - **M1.1:** full `ADGE` ARM9 memory map, 296-function NitroSDK call surface, `NitroMain`/VBlank/overlay trace, all 30 overlays mapped, and unmatched catalog in [docs/AUDIT_ADGE.md](docs/AUDIT_ADGE.md).
    - **M1.2:** clean-room `.nds` ROM container, NitroFS FNT/FAT/overlay reader, NARC archive reader, and DS LZ77/RLE/Huffman decompressors in `platform/fs/` with CTest suite `test_fs`.
    - **M1.3:** minimal PC application shell (`platform/app/` — Win32/OpenGL windowing, dual-screen touch mapping, DS key mapping, audio hook, monotonic timer, RTC, and headless mode) + `nintendogs_native` executable wired into `CMakeLists.txt`.
    - **M1.4:** Tier-1 clean-room Nitro SDK PC shims (`include/nitro/` + `platform/nitro/`): `OS`, `MI`, `FX`/`MATH`, `FS`, `CARD`, and `RTC`, verified with CTest suite `test_nitro`.
  - **M2 — Unmatched Code Bridge & First Native Boot:**
    - **M2.1:** hybrid unmatched-code strategy documented in [docs/UNMATCHED_STRATEGY.md](docs/UNMATCHED_STRATEGY.md) (NitroSDK/MSL replaced by clean-room PC shims, static overlays, 64-bit-clean C porting, incremental decomp/lifting for remaining unmatched routines).
    - **M2.2:** Tier-2 Nitro SDK shims (`GX`/`G3`/`PAD`/`TP`/`PM`/`WM`/`SND`/`MIC`) and 64-bit-clean `game/` library compiling cleanly on x64 in both vanilla and `-DNINTENDOGS_AP=ON` builds.
    - **M2.3:** first native boot verified (`NitroMain` → `engine_system_init` → NitroFS probe → `ov002`/`ov009` overlay dispatch → `TITLE_SCREEN` loop with VBlank pacing), passing CTest suite `test_boot` and `nintendogs_native --headless`.
  - **M3 — DS 3D GX + 2D Graphics, Audio, Touch & Mic:**
    - **M3.1:** DS 2D engine (`include/nitro/g2.h`, `platform/gfx/ds_2d.c`: BG0–BG3 text/affine/bitmap, OAM sprites, RGB555 palettes, blending, NCLR/NCGR/NSCR/NCER parsers) and dual-screen compositor (`platform/gfx/compositor.c`: stacked, side-by-side, 16:9 PiP), verified via `test_gfx2d`.
    - **M3.2:** DS 3D Geometry Engine (`include/nitro/g3.h`, `platform/gfx/ds_3d.c`, `platform/nitro/nitro_g3.c`: matrix stack, lighting, texture formats, NSBMD/NSBTX parsers, software rasterizer + widescreen frustum hook), verified via `test_gfx3d`.
    - **M3.3:** DS audio & microphone (`platform/audio/ds_audio.c`: SDAT parser, IMA-ADPCM decoder, 16-channel stereo mixer, PC mic ring buffer + No-Mic Voice Command Fallback), verified via `test_audio`.
    - **M3.4:** Playable vanilla gameplay loop (`game/gameplay.c`: adopt/name puppy, pet/feed/water/brush/wash/toys, voice & no-mic tricks, walks, contests, shop, checksummed CARD save/reload), verified via `test_gameplay`.
  - **M4 — Native 16:9 Widescreen, 60 FPS & QoL:**
    - **M4.1–M4.3:** native 16:9/21:9 projection & widened touch-to-3D raycasting, 60 FPS interpolated pacer over 30 Hz sim, RTC time-skip, rolling save backups, screen filters, and remappable controls (`game/pc_options.c`), verified via `test_pc_enhancements`.
  - **M5 — Archipelago Multiworld (`nintendogs.apworld` + Native Client):**
    - **M5.1–M5.3:** randomizer spec in [docs/ARCHIPELAGO.md](docs/ARCHIPELAGO.md), `apworld/nintendogs/` with logic solver, YAML template & `pytest` suite (`3/3`), and native C++ client + Play Solo offline generator under `ap/` behind `-DNINTENDOGS_AP=ON`, verified via `test_ap_client`.
  - **M6 — Packaging, Multi-Edition Support & Player Hub:**
    - **M6.1–M6.3:** cross-platform CI (`.github/workflows/ci.yml`), multi-edition ROM detector (`platform/fs/editions.c`, `test_editions`) covering Dachshund, Chihuahua, Lab, Shiba, Dalmatian, and Best Friends, and GitHub Pages Player Hub in `site/`.
- **Next up (start here):**
  - **v0.3.0** release prepared: full 30-bone `NSBCA` skeletal rendering, thread-safe `DsAudioMixer` & `SseqPlayer`, DS BIOS Huffman fix, atomic `CARD` saves, cached SDAT/3D texture & MVP fast paths, **pixel-art & 3D texture upscaling** (MMPX 2x, xBR 2x, GDAPT anti-dither + MMPX 2x), **up to 8x 3D resolution scaling**, **4x MSAA + trilinear mipmaps**, **high-FPS interpolated presentation (30/60/120/144/240/Unlimited)** with sub-ms frame pacing, **full Archipelago multiworld protocol** (`RoomInfo`, `Connected`, `slot_data`, `players`, `DataPackage`, `LocationScouts`/`LocationInfo`, `PrintJSON`, `RoomUpdate`, `ConnectionRefused`, bulk reconnect replay suppression, offline check reconciliation), **stacked color-coded in-game notifications** with sender/recipient usernames & expanded 5x7 HUD font, **upgraded in-game AP panel** (password, disconnect, live inventory/status bar, 8-line color-coded log), **Archipelago `PerGameCommonOptions` + Universal Tracker (`ut_can_gen_without_yaml` / `interpret_slot_data`)**, **interactive Neighborhood Walk Map + live WebSocket session tracker + Spoiler.txt parser** on the Player Hub, **PopTracker pack** (`tracker/`), and cross-platform CI/release packaging. Ready for ongoing upstream `ADGE` decomp sync.

---

## Milestones

### M1 — Decomp Audit, ROM Loader & Boot Harness
- [x] **M1.1** Audit `references/liolu-nintendogs` (`ADGE`): list every Nitro SDK symbol (`OS_*`, `GX_*`, `G3_*`, `G2_*`, `FS_*`, `TP_*`, `MIC_*`, `SND_*`, `RTC_*`, `CARD_*`, `MI_*`, `FX_*`, `MATH_*`) called by matched code, identify the main loop (`NitroMain` / VBlank), and catalog remaining unmatched functions. ([docs/AUDIT_ADGE.md](docs/AUDIT_ADGE.md))
- [x] **M1.2** Implement a clean C/C++ `.nds` ROM container & NitroFS (`FS_*`) reader in `platform/fs/` (reads directly from a user-supplied `assets/*.nds` dump without extracting copyrighted files into the repo), with unit tests in `tests/`.
- [x] **M1.3** Stand up the minimal PC application shell in `platform/` (SDL3/SDL2 window, OpenGL/Vulkan context, mouse/touch input, keyboard, audio device, timer/RTC) and wire it into `CMakeLists.txt`.
- [x] **M1.4** Implement the first tier of Nitro SDK PC shims (`include/nitro/` + `platform/nitro/`): `OS` threads/ticks/heaps/locks, `MI` memory/DMA/decompression (LZ77/RLE/Huffman), `FX`/`MATH` fixed-point math, `FS` filesystem, `CARD` save storage, `RTC` clock.

### M2 — Unmatched Code Bridge & Game Logic Compilation
- [x] **M2.1** Decide and implement the strategy for the ~41.5% unmatched functions in `ADGE`:
  - Prefer decompiling high-leverage engine/main-loop/camera/gameplay functions directly to portable C (and contributing matches upstream where helpful).
  - For bulk unmatched routines, evaluate AOT C lifting via `references/ndsrecomp` or targeted C reimplementation so the entire `ADGE` binary compiles natively as C/C++.
- [x] **M2.2** Compile `game/` against `include/nitro/` on x64 Windows/Linux/macOS (resolving 32-bit pointer assumptions, struct packing/alignment, endianness, and overlay loading).
- [x] **M2.3** Reach first boot: `NitroMain` executes, initializes heaps/NitroFS, and enters the title/boot state machine without crashing.

### M3 — DS 3D GX + 2D Graphics, Audio, Touch & Mic
- [x] **M3.1** Implement DS 2D engine (`G2_*`, BG layers, OAM sprites, palettes, affine transforms) and dual-screen compositor (configurable side-by-side, stacked, and 16:9 main + PiP layouts).
- [x] **M3.2** Implement DS 3D Geometry Engine (`G3_*` / `GX_*` command list, matrix stack, lighting, toon/shadow, NSBMD/NSBTX textures) on OpenGL/Vulkan with high-resolution internal rendering.
- [x] **M3.3** Implement DS audio (`SND_*` / SDAT sequences, waves, streams) and PC microphone capture (`MIC_*`) plus an optional **no-mic button/menu fallback** for calling dogs and performing tricks.
- [x] **M3.4** Reach fully playable vanilla loop: adopt a puppy, name it, pet/feed/groom/play with toys, go on walks, enter contests, and save/reload cleanly.

### M4 — Native 16:9 Widescreen & 60 FPS Enhancements
- [x] **M4.1** Native 16:9 / ultrawide 3D viewport expansion (using `references/widemelon` as a reference for projection & frustum handling) with un-stretched 2D HUD and corrected touch-to-3D raycasting for petting and toys.
- [x] **M4.2** 60 FPS mode: audit VBlank pacing and 30 Hz-coupled animations/physics in `game/`, then implement clean 60 FPS rendering (frame interpolation or native 60 Hz tick scaling) without speeding up gameplay or breaking timers.
- [x] **M4.3** Quality-of-life options: configurable RTC time-skip / fast-forward, automatic rolling save backups, screen filters, and remappable controls.

### M5 — Archipelago Multiworld Integration (`nintendogs.apworld` + Native Client)
- [x] **M5.1** Design the Archipelago randomizer spec (`docs/ARCHIPELAGO.md`):
  - **Locations:** contest trophies (Disc, Agility, Obedience — Beginner through Championship), walk presents/trash finds, breed unlocks, trainer point milestones, shop milestones, trick mastery.
  - **Items:** progressive items/toys/accessories/records/interior styles, breed unlocks, cash/trainer point bundles, progressive contest permits, optional traps.
  - **Goals:** Championship sweeps, Trainer Points target, or collection goals.
- [x] **M5.2** Build `apworld/nintendogs/` with logic, options, YAML templates, and `pytest` suite.
- [x] **M5.3** Integrate the native C++ Archipelago client under `ap/` (`-DNINTENDOGS_AP=ON`): in-game connection setup, room chat, `!hint`, item receipt notifications, location hooks directly in `game/`, and **Play Solo** offline seed generation.

### M6 — Packaging, Multi-Edition Support & Player Hub
- [x] **M6.1** Cross-platform CI builds and GitHub Releases (Windows, Linux, macOS, Steam Deck).
- [x] **M6.2** Support additional DS editions (*Chihuahua*, *Labrador*, *Shiba*, *Dalmatian*, *Best Friends*) via unified ROM detection / asset descriptors.
- [x] **M6.3** GitHub Pages player hub in `site/` (setup checklist, YAML builder, tracker).

---

## Standing Decisions

- **Primary target first:** *Nintendogs: Dachshund & Friends* (USA, `ADGE`) because `liolu/nintendogs` has 58.54% code and 100% data matched for `ADGE`. Other DS editions share nearly all code and will be added after `ADGE` is playable.
- **No Nintendo IP in Git:** never commit `.nds` ROMs, BIOS dumps, extracted NARC/NSBMD/SDAT files, or copyrighted Nintendo SDK headers. Everything in `include/nitro/` must be a clean-room PC shim.
- **Build separation:** keep Archipelago integration behind `-DNINTENDOGS_AP=ON` (mirroring `ctr-decrypted`'s `-DCTR_AP=ON`) so the vanilla native port always builds cleanly on its own.
- **Reference repos stay local:** keep upstream clones (`liolu/nintendogs`, `ndsrecomp`, `widemelon`) in gitignored `references/`, fetched via `python tools/fetch_references.py`.
- **Not planned (for now):** 3DS *Nintendogs + Cats* port (separate engine/hardware), DS Bark Mode wireless ad-hoc netplay (Archipelago multiworld replaces social interaction).
