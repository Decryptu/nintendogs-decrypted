# Architecture

Technical plan for porting **Nintendogs (NDS, `ADGE`)** to native PC C/C++ with **16:9 widescreen**, **60 FPS**, and built-in **Archipelago**.

## High-Level Layers

```
┌─────────────────────────────────────────────────────────────┐
│  Nintendogs Game Logic (game/)                              │
│  - Matched C from liolu/nintendogs (ADGE: 58.5% code, 100%  │
│    data) + completed/lifted remaining functions             │
│  - Archipelago hooks guarded by #ifdef NINTENDOGS_AP        │
└──────────────────────────┬──────────────────────────────────┘
                           │ calls Nitro SDK APIs
┌──────────────────────────▼──────────────────────────────────┐
│  Clean-Room Nitro SDK PC Shim (include/nitro/, platform/)   │
│  OS | MI | FX/MATH | FS | CARD | RTC | PAD/TP | MIC | SND   │
│  GX / G3 (3D) | G2 (2D)                                     │
└──────────────────────────┬──────────────────────────────────┘
                           │
┌──────────────────────────▼──────────────────────────────────┐
│  PC Platform & Rendering Layer (platform/)                  │
│  - Windowing / Input / Audio / Mic (SDL3 or SDL2)           │
│  - High-res 16:9 DS 3D GX Renderer (OpenGL / Vulkan)        │
│  - DS 2D BG/OAM Compositor + Dual-Screen / PiP Layout       │
│  - Direct .nds NitroFS Reader (reads user's assets/*.nds)   │
│  - Native Archipelago Client (ap/) when NINTENDOGS_AP=ON    │
└─────────────────────────────────────────────────────────────┘
```

## Key Subsystems

### 1. Game Code & Unmatched Functions (~41.5% remaining in `ADGE`)
`liolu/nintendogs` currently has **7,369 / 8,610 functions matched (58.54%)** and **100% of data matched** for `ADGE` (*Dachshund & Friends*, USA).
- **Portability notes:** Original DS code assumes 32-bit ARM little-endian pointers, `fx32` (1.19.12 fixed-point), and overlay memory addresses. On 64-bit PC builds, we either compile with 64-bit-clean pointer handling (auditing any `u32`↔pointer casts) or use an explicit virtual-address/offset table for serialized structs.
- **Unmatched functions:** Prioritize decompiling core engine loops, camera/projection, physics/animation, and gameplay state machines directly to C. Use `references/ndsrecomp` as a reference/fallback for lifting bulk unmatched ARM9 routines during early bring-up so we can reach a booting executable faster, then replace lifted routines with clean C over time.

### 2. NitroFS Asset Loading (`platform/fs/`)
- Reads directly from the user's retail `.nds` ROM header, FNT (File Name Table), and FAT (File Allocation Table) in memory/on demand.
- Supports NARC archives and LZ77/RLE/Huffman (`MI_Uncompress*`) transparently.
- Zero copyrighted assets are stored in the repository.

### 3. Graphics: DS 3D GX + 2D Engine (`platform/gfx/`)
- **DS 3D (`G3_*` / `GX_*`):** Implement the DS geometry command list, projection/position/vector/texture matrix stacks, directional lighting, vertex colors, alpha/polygon IDs, and DS texture formats (A3I5, 4/16/256-color paletted, 4x4 texel compressed, A5I3, direct 16-bit) on modern OpenGL or Vulkan.
- **Native 16:9 / Ultrawide:** Expand the 3D projection matrix and framebuffer aspect ratio cleanly while keeping 2D BG/OAM UI elements un-stretched (see `references/widemelon` for DS 3D viewport widening and culling behavior).
- **Touch-to-3D Mapping:** *Nintendogs* places the primary 3D view on the touch (bottom) screen during kennel/petting/toy interaction. When widening the 3D viewport to 16:9, map mouse coordinates through the widened viewport back to normalized touch/raycast coordinates so petting and throwing toys align 1:1 with the cursor.
- **Dual-Screen Layouts:** Support side-by-side, stacked, and **16:9 Primary + PiP/Side-Panel Secondary** layouts.

### 4. 60 FPS Strategy
*Nintendogs* targets **30 FPS** on DS hardware.
- **Phase 1 (Boot & Vanilla):** Run at exact 30 Hz logic/render pacing to guarantee 1:1 parity and catch bugs early.
- **Phase 2 (60 FPS):** Audit VBlank wait points and frame-coupled timers/animations in `game/`. Prefer decoupled 60+ FPS camera/bone/transform interpolation over a 30 Hz simulation tick (avoids breaking physics, throw arcs, and AI timers), with optional 60 Hz sim where clean.

### 5. Audio, Microphone & Voice-Command Fallback (`platform/audio/`)
- **Audio (`SND_*`):** Decode and mix DS SDAT sequences (SSEQ), sound banks (SBNK), wave archives (SWAR), and streams (STRM) via a clean C/C++ mixer.
- **Microphone (`MIC_*`):** Capture real PC microphone input and feed PCM samples to the DS mic buffer so native voice recognition works.
- **No-Mic Fallback:** Expose an optional in-game menu/hotkey that injects or bypasses recognized voice-command IDs (calling a dog by name, triggering taught tricks) so players without a microphone can still complete all checks.

### 6. Real-Time Clock (`RTC_*`) & Save Storage (`CARD_*`)
- Map `CARD_*` EEPROM/Flash reads & writes to local per-slot save files under `saves/` with automatic rolling backups.
- Map `RTC_*` to host system time plus a configurable offset/fast-forward control so Archipelago players aren't hard-gated by real-world wait times (walk cooldowns, daily contest limits, shop stock rotation).

### 7. Archipelago Integration (`ap/` and `apworld/`)
- Guard all in-game Archipelago hooks with `#ifdef NINTENDOGS_AP` so vanilla builds remain clean.
- Embed the C++ Archipelago client directly into the native executable (connection setup, in-game room chat, `!hint`, item toast feed, and **Play Solo** local seed generation).
- Keep the Python world in `apworld/nintendogs/` with unit tests covering logic, options, and seed generation.
