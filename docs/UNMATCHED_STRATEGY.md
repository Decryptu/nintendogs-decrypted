# Unmatched Code Bridge & Native Compilation Strategy (M2.1)

This document records the architecture decision for bridging the remaining ~41.5% unmatched code bytes (~1,241 functions) in `references/liolu-nintendogs/versions/ADGE` so the entire game compiles natively as 64-bit C/C++ on Windows, Linux, and macOS.

## Evaluation of `references/ndsrecomp`

`references/ndsrecomp` (v0.6.11) is a full dual-CPU (ARM9 + ARM7) DS static recompiler + Dynarmic JIT + hardware bus runtime. Adopting its full runtime would require ARM7/ARM9 BIOS images and full DS memory-bus emulation, which conflicts with our goal of a clean native PC port with native 16:9 rendering, 60 FPS, and direct C/C++ Archipelago hooks.

However, `ndsrecomp`'s ARMv5TE instruction decoder/lifter remains a useful reference if we need to lift isolated unmatched ARM9 routines to C during overlay bring-up.

## Chosen Hybrid Strategy

1. **Replace NitroSDK + MSL with Clean-Room PC Shims (~137 KB removed from porting scope):**
   - `docs/AUDIT_ADGE.md` shows NitroSDK (`OS`, `GX`, `G2`, `G3`, `MI`, `FX`, `MATH`, `FS`, `CARD`, `RTC`, `TP`, `PM`, `PAD`, `SND`, `MIC`, `WM`) and MSL occupy contiguous address ranges in `arm9.bin`.
   - `game/adge_sdk_bridge.c` maps the `ADGE` SDK function addresses directly to our clean-room shims in `include/nitro/` and `platform/nitro/`.
   - `ov007` (Bark Mode wireless, 28 unmatched functions) and DS-specific ITCM IRQ vectoring are skipped/stubbed on PC.

2. **64-Bit-Clean Native C Porting (`game/`):**
   - Matched C from `liolu/nintendogs` uses 32-bit `s32` / `M2C_UNK` slots to pass pointers and function pointers (e.g. `func_02003008((s32) func_0210dafc)`).
   - Ported files in `game/` widen pointer-carrying parameters/fields to `uintptr_t` / typed pointers (`void *`, `SceneEntryFn`) while preserving exact gameplay logic and data layout.
   - All 30 overlays (`ov000`–`ov029`) are compiled statically into `nintendogs_game`; `FS_LoadOverlay` / `FS_UnloadOverlay` track active overlay state and reset per-overlay `.bss` without runtime code relocation.

3. **Incremental Resolution of Remaining Unmatched Game Functions:**
   - **Priority 1 (Boot & Core Loop):** Already 100% matched (`main`, `func_0200303c`, `func_0200313c`, `func_02002e60`, `func_0210dafc`, `func_0200412c`, `func_02003fa4`, `func_02003eec`). Ported directly to `game/` for M2.2–M2.3 first boot.
   - **Priority 2 (Core Engine, Camera, Physics, Kennel `ov003`, Walk `ov004`, Bath `ov005`, Contests `ov006`):** Decompile high-leverage unmatched functions directly to portable C as each gameplay scene is brought up.
   - **Priority 3 (Bulk Leaf / Utility Routines):** Lift remaining self-contained ARM9 routines to C against the native ABI on demand, then clean up into idiomatic C.
