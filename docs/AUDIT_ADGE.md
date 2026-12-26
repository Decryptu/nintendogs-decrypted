# ADGE Decompilation Audit (Milestone 1.1)

Audit of `references/liolu-nintendogs/versions/ADGE` (*Nintendogs: Dachshund & Friends*, USA, game code `ADGE`, NitroSDK `2.1.30000`, `mwccarm` 1.2/sp2p3 & 2.0/sp1p5).

This report maps the ARM9 binary layout, the exact NitroSDK / NitroSystem API surface called by game code, the boot & per-frame VBlank loop, all 30 overlays (`ov000`–`ov029`), and the remaining unmatched functions.

---

## 1. Overall Decompilation Status (`ADGE`)

From `progress/report.json.gz` and `config/usa/arm9/`:

- **Total functions:** 8,610 (`7,369` matched = **85.59%** by function count)
- **Total code:** 1,740,454 bytes (`1,018,848` matched = **58.54%** by byte count; `721,606` bytes unmatched across `1,241` functions)
- **Total data:** 231,184 bytes (**100.00%** matched across 5,034 data units in `src/data/`)
- **Symbol naming:** Only 21 functions in `main` have human names in `symbols.txt` (18 BIOS SWI stubs, `Entry`, `AutoloadCallback`, `main`). The remaining functions use address-based names (`func_XXXXXXXX`, `func_ovNNN_XXXXXXXX`), with 128 NitroSDK / NitroSystem / MSL functions already identified via donor matches in `src/donor/`.

---

## 2. ARM9 Memory Map (`main`, `itcm`, `dtcm`)

### `main` (`arm9.bin`: `.text` `0x02000000–0x02124D14`, `.rodata` `0x02124D14–0x02134F18`, `.data` `0x02134F20–0x0214CBC0`, `.bss` `0x0214CBC0–0x0215A0A0`)

| Address Range | Region / Subsystem | Matched Funcs | Matched Code | Direct Calls from Game |
|---|---|---:|---:|---:|
| `0x02000000–0x020007FF` | NitroSDK BIOS SWI wrappers (`SVC_*`) | 18 / 18 | 76 / 76 B (100.0%) | via SWI stubs |
| `0x02000800–0x02000B23` | NitroSDK `crt0` (`Entry`, `AutoloadCallback`, `BuildInfo`) | 7 / 7 | 768 / 768 B (100.0%) | boot only |
| `0x02000B24–0x02000B47` | **Game Entry (`main` / `NitroMain`)** | 1 / 1 | 36 / 36 B (100.0%) | — |
| `0x02000B48–0x02002E47` | NitroSDK early-linked (`TP`, `PM`, `MIC`/PXI) | 70 / 70 | 8,960 / 8,960 B (100.0%) | 22 funcs (33 sites) |
| `0x02002E48–0x0205AD2B` | **Nintendogs Core Engine & Gameplay** | 1,375 / 1,624 | 229,504 / 360,164 B (63.7%) | — |
| `0x0205AD2C–0x020638FF` | Metrowerks ARM Runtime & MSL C Library | 37 / 85 | 3,584 / 32,688 B (11.0%) | 22 funcs (356 sites) |
| `0x02063900–0x020653BF` | NitroSDK `WM` (Wireless / Bark Mode) | 49 / 50 | 6,564 / 6,840 B (96.0%) | 24 funcs (48 sites) |
| `0x020653C0–0x0206661F` | NitroSDK `CARD` (ROM & Backup Save) | 31 / 32 | 4,368 / 4,708 B (92.8%) | 8 funcs (13 sites) |
| `0x02066620–0x0206873F` | NitroSDK `FX` / `MATH` / `CP` (Fixed-point, Matrix, Vec) | 43 / 49 | 8,340 / 8,466 B (98.5%) | 25 funcs (1,018 sites) |
| `0x02068740–0x0206C32F` | NitroSDK `GX` / `G2` / `G3` / `G3X` (2D/3D Graphics) | 162 / 163 | 14,856 / 15,352 B (96.8%) | 89 funcs (227 sites) |
| `0x0206C330–0x0206D08F` | NitroSDK `MI` (DMA, `CpuCopy`, LZ77/RLE/Huff) | 30 / 31 | 3,400 / 3,414 B (99.6%) | 12 funcs (192 sites) |
| `0x0206D090–0x0207097F` | NitroSDK `PXI`, low-level `SND`, `MIC`, `RTC` | 103 / 105 | 12,688 / 14,580 B (87.0%) | 24 funcs (87 sites) |
| `0x02070980–0x0207490F` | NitroSystem `NNS_Snd` (SDAT, Players, Streams, Heap) | 148 / 151 | 14,380 / 16,268 B (88.4%) | 62 funcs (442 sites) |
| `0x02074910–0x0207C55B` | NitroSystem `NNS_G3d` (NSBMD/NSBTX/NSBCA/NSBTP/NSBTA) | 120 / 131 | 21,752 / 31,820 B (68.4%) | 16 funcs (101 sites) |
| `0x0207C55C–0x0207CFD3` | NitroSystem `NNS_Gfd` (VRAM Texture & Palette Alloc) | 59 / 59 | 2,680 / 2,680 B (100.0%) | 7 funcs (206 sites) |
| `0x0207CFD4–0x0207ED1F` | NitroSystem `NNS_Fnd` (ExpHeap, FrameHeap, Lists) | 72 / 76 | 5,864 / 7,500 B (78.2%) | 29 funcs (187 sites) |
| `0x0207ED20–0x0208672B` | NitroSDK `OS` (IRQ, Threads, Ticks, Alarms, Arena) | 183 / 201 | 16,680 / 31,244 B (53.4%) | 72 funcs (842 sites) |
| `0x0208672C–0x02088EFF` | NitroSDK `FS` (NitroFS Archives, Files, Overlays) | 70 / 74 | 8,296 / 10,252 B (80.9%) | 20 funcs (141 sites) |
| `0x02088F00–0x02124D14` | **Nintendogs High-Level Game Systems** | 2,586 / 2,974 | 347,932 / 638,428 B (54.5%) | — |

**High-level rollup of `main` (`arm9.bin`):**
- **Nintendogs Game Logic (`main`):** 3,962 / 4,599 funcs (86.1%), 577,472 / 998,628 B (57.8%)
- **NitroSystem (`NNS_*`):** 399 / 417 funcs (95.7%), 44,676 / 58,268 B (76.7%)
- **NitroSDK + MSL + SVC (`main`):** 803 / 885 funcs (90.7%), 88,580 / 137,348 B (64.5%)

### Autoloads (`itcm`, `dtcm`)
- **`itcm` (`0x01FF8000–0x01FFE698`):** 58 functions (27,374 B total; 40 functions / 25,582 B in report, 0% matched). Includes the master ARM9 IRQ dispatcher (`func_01ffdc94`, installed into DTCM IRQ vector `0x027C3FFC` by `Entry`) and hot inner-loop routines (including the largest single unmatched function in the ROM, `func_01ffb34c`, 9,644 B).
- **`dtcm` (`0x027C0000–0x027C4000`):** Data-only (18 symbols, 0 functions). Holds IRQ/SVC stacks, IRQ check flags (`0x027C3FF8`), and IRQ handler pointer (`0x027C3FFC`).

---

## 3. NitroSDK & NitroSystem API Surface Called by Game Code

Directly replacing the NitroSDK + MSL regions with clean-room PC shims (`include/nitro/`, `platform/`) eliminates the need to port DS hardware register pokes or MSL runtime assembly. The game calls **296 unique NitroSDK functions** (excluding MSL and `NNS_*`):

| Subsystem | Unique SDK Funcs Called | Total Call Sites | Key Identified Functions & Notes |
|---|---:|---:|---|
| **`OS`** | 72 | 842 | `OS_Init` (`0x02080284`), `OS_GetTick` (`0x02080978`), `OS_SetIrqFunction` (`0x0207ef2c`), `OS_EnableIrqMask` (`0x0207ed9c`), `OS_WaitIrq` (`0x0207eb80`), `OS_CreateThread`, `OS_SetThreadPriority`, `OS_WakeupThread`, `OS_RescheduleThread`, `OS_GetMainArenaLo`/`Hi` (`0x0208050c`/`0x02080520`) |
| **`GX` / `G2` / `G3`** | 89 | 227 | `GX_Init` (`0x02068740`), `GX_DispOff` (`0x020688f4`), `GXS_DispOff` (`0x0206884c`), `GX_VBlankIntr` (`0x02068894`), `GX_HBlankIntr` (`0x020688c4`), `GX_SetBankFor*` (`0x02068a8c–0x02069304`), `G3X_InitTable` (`0x0206a5fc`), `G3_*` geometry FIFO writers, `G2_*` 2D BG/OAM/blending/master brightness |
| **`FX` / `MATH` / `CP`** | 25 | 1,018 | `MTX_Concat22` (`0x02066724`), `MTX_TransApply43` (`0x020676f4`), `VEC_Normalize` (`0x02006a20`), `VecFx16_CrossProduct` (`0x020680a0`), `VecFx16_DotProduct` (`0x020681a8`), `FX_AtanIdx` (`0x02068654`), `CP_Div`/`CP_Sqrt` |
| **`PXI` / `SND` / `MIC` / `RTC`** | 24 | 87 | Low-level ARM7 IPC (`PXI`), sound command queue (`SND`), microphone capture (`MIC`), real-time clock (`RTC`). Note: `SND_WriteInstData` / `SND_ReadInstData` also appear at `0x020C608C`–`0x020C629C`. |
| **`WM`** | 24 | 48 | `WM_Init` (`0x020641a8`), `WM_SetPortCallback` (`0x020645f0`), `WMi_SendCommand` (`0x02063de0`). Used for Bark Mode wireless; stubbed cleanly on PC. |
| **`TP` / `PM`** | 22 | 33 | `TP_RequestSetStabilityAsync` (`0x0200150c`), `PM_Initialize` (`0x02002cb8`), `PM_GoSleepMode` (`0x0200245c`) |
| **`FS`** | 20 | 141 | `FS_Init` (`0x02088344`), `FS_SetDefaultDMA` (`0x02088414`), `FS_OpenFileFast` (`0x0208801c`), `FS_SeekFile` (`0x02087e04`), `FS_LoadOverlay` (`0x02088760`), `FS_UnloadOverlay` (`0x0208870c`), `FS_LoadOverlayInfo` (`0x02088b24`), `FS_LoadOverlayImage` (`0x02088a84`), `FS_RegisterArchiveName` (`0x02087708`), `FS_LoadArchiveTables` (`0x02087404`) |
| **`MI`** | 12 | 192 | `MI_DmaCopy*`/`MI_DmaFill*` (`0x0206c338–0x0206c6d8`), `MI_UncompressLZ*` (`0x0206cf08`), `MI_CpuCopy*`/`MI_CpuFill*` |
| **`CARD`** | 8 | 13 | `CARD_Init` (`0x02065cc0`), backup EEPROM/Flash read/write (`CardSave_*`), ROM page reads (`CardRom_*`) |
| **`PAD`** | direct MMIO | 1 | `func_02006350` reads `REG_KEYINPUT` (`0x04000130`) directly |
| **`MSL` / Runtime** | 22 | 356 | Standard C library (`memcpy`, `memset`, `sprintf`, `strcmp`, 64-bit integer/FP helpers) — map directly to host libc/compiler intrinsics |
| **`NNS_*` (NitroSystem)** | 114 | 936 | `NNS_Snd` (62 funcs, `/Audio/sound_data.sdat`), `NNS_Fnd` (29 funcs), `NNS_G3d` (16 funcs, `.nsbmd`/`.nsbca`/`.nsbtp`/`.nsbta`), `NNS_Gfd` (7 funcs). High match rate (95.7% funcs) — can compile `NNS_Fnd`/`NNS_G3d` directly or shim at the `NNS_*` layer. |

### BIOS SWI Calls Referenced in Matched Code
`Mod` (84 files), `Div` (15), `WaitByLoop` (7), `CpuSet` (5), `Sqrt` (5), `GetCRC16` (3), `Halt` (3), `IntrWait` (2), `VBlankIntrWait` (1), `BitUnPack` (1), `CpuFastSet` (1), `LZ77UnCompReadNormalWrite8bit` (1), `LZ77UnCompReadByCallbackWrite16bit` (1), `RLUnCompReadNormalWrite8bit` (1), `RLUnCompReadByCallbackWrite16bit` (1), `HuffUnCompReadByCallback` (1), `SoftReset` (1), `IsDebugger` (1).

### Direct Hardware MMIO Accesses in Game Code
In addition to calling NitroSDK, matched game code touches DS MMIO directly in a few places that will need clean macro/shim helpers:
- **2D Main (`0x04000000–0x0400006C`) & Sub (`0x04001000–0x0400106C`):** `DISPCNT`, `VCOUNT` (`0x04000006` in HBlank), `MASTER_BRIGHT` (`0x0400006C` / `0x0400106C`).
- **3D GX (`0x04000320–0x040006A4`):** `REG_GX_SWAP_BUFFERS` (`0x04000540` in `func_02003fa4`).
- **`POWCNT1` (`0x04000304`):** 42 functions toggle LCD/2D/3D power or main/sub screen swap (`BIT(15)`).
- **`REG_IME` (`0x04000208`) & `REG_KEYINPUT` (`0x04000130`).**

---

## 4. Boot Sequence, Main Loop & VBlank Architecture

1. **`Entry` (`0x02000800`, `src/auto/Entry.c`):** Standard NitroSDK `crt0`: disables IME, initializes SVC/IRQ/SYS stacks in DTCM (`0x027C0000`), clears DTCM/palette/OAM, decompresses static binary & autoloads (`itcm`/`dtcm`), clears `.bss`, installs ITCM IRQ dispatcher (`func_01ffdc94`) at `0x027C3FFC`, runs static initializers, and branches to `main`.
2. **`main` (`0x02000B24`, `src/auto/main.c` — `NitroMain`):**
   ```c
   void main(void) {
       func_0200303c();                    // Platform & engine init
       func_02003008((s32) func_0210dafc); // Launch root scene
   }
   ```
3. **Engine Init (`func_0200303c` → `func_0200313c`):**
   - Calls `OS_Init`, `OS_GetTick`, `GX_Init`, `GX_DispOff`, `GXS_DispOff`.
   - Registers VBlank IRQ (`func_0200347c`, sets bit 0 in DTCM `0x027C3FF8`) and HBlank IRQ (`func_020033f8`, reads `REG_VCOUNT` `0x04000006` and dispatches 3 per-scanline callbacks).
   - Enables VBlank/HBlank interrupts, `PM_Initialize`, `FS_Init(-1)`, `FS_SetDefaultDMA(-1)`.
   - Initializes main & extended heaps from `OS_GetMainArenaLo`/`Hi`.
4. **Scene / Overlay Runner (`func_02002e60`):**
   - Pushes a scene context onto `data_0214cd58`, allocates per-scene sub-heaps, loads the scene's overlay via `FS_LoadOverlay(0, overlay_id)` if `overlay_id != -1`, invokes the scene entry function pointer, unloads the overlay via `FS_UnloadOverlay(0, overlay_id)`, and frees the scene heaps.
5. **Top-Level Game Loop (`func_0210dafc`):**
   - Runs `func_0210db8c()` (game subsystem & sound/save init), enters the boot/title/save-check scene (`func_021125bc`), optionally runs `func_02122dd4`, then loops forever dispatching main gameplay scenes (`func_02111e2c` / `func_021125b4`).
6. **Per-Frame Loop (seen in `func_021125bc`):**
   ```c
   do {
       func_0200412c();   // Frame begin: record OS_GetTick(), reset GX if 3D active, poll input
       scene_update();    // Scene logic & 3D/2D command submission
       func_02003fa4();   // Flush 2D/3D, write REG_GX_SWAP_BUFFERS (0x04000540),
                          // wait N VBlanks via OS_WaitIrq(1, 1) where N = *(u16*)data_0214cd98,
                          // apply MASTER_BRIGHT to Main/Sub
       func_0207cb18();   // Flush VRAM / NNS_Gfd state
       func_02003eec();   // Post-VBlank frame counter increment & frame timing stats
   } while (!scene_done);
   ```
   > **60 FPS Hook Point (for M4.2):** The VBlank wait count in `func_02003fa4` is controlled directly by `*(u16 *)data_0214cd98` (`for (i = 0; i < *(u16 *)data_0214cd98; i++) OS_WaitIrq(1, 1);`).

---

## 5. Overlay Map (`ov000`–`ov029`)

All 30 overlays load at the same base address (`0x0215A0A0`, immediately after `main`'s `.bss` end `0x0215A0A0`), meaning only one overlay is resident at a time — managed cleanly by `func_02002e60`.

| Overlay | Funcs (Matched / Total) | Code Size (Matched %) | Identified Role / Notable Strings |
|---|---:|---:|---|
| `ov000` | 3 / 6 | 1,388 B (38.0%) | Small scene/utility overlay |
| `ov001` | 6 / 15 | 8,508 B (5.7%) | Training book / care / disc / trick guides (`care_`, `disc_`, `trick_`, `training.bncl`) |
| `ov002` | 3 / 6 | 1,876 B (23.5%) | Health & safety warning / rating screen (`/2D/warning.narc`, `rating.NCGR`) |
| **`ov003`** | **1,370 / 1,541** | **255,776 B (72.3%)** | **Largest overlay** — core kennel / main gameplay mode logic |
| **`ov004`** | **218 / 276** | **81,180 B (69.4%)** | Walk / map / UI layout (`UL_01..03`, `UR_01..04`, `DL_01..03`, `DR_01..04`) |
| **`ov005`** | **122 / 183** | **48,200 B (37.7%)** | Bath / grooming mode (`/Item/bath_steam.narc`, `shower_a.nsbta`, `shwater_in/out`) |
| **`ov006`** | **77 / 112** | **40,124 B (49.4%)** | Agility Trial contest (`Ag_Hurdle_a/b.nsbmd`, `Ag_Bar_a.nsbmd`, `Ag_Seesaw_a/b.nsbmd`) |
| `ov007` | 39 / 67 | 17,104 B (20.9%) | Bark Mode wireless (`WM_STAT`, `PARENT`/`CHILD`, `AID`/`CHAN`/`LNK`) |
| `ov008` | 5 / 9 | 1,720 B (28.6%) | Puppy animation/preview (`wink_a.nsbtp`) |
| `ov009` | 7 / 11 | 3,188 B (22.2%) | Nintendo logo boot splash (`/ninlogo.NCGR`, `/ninlogo.NCLR`) |
| `ov010` | 3 / 7 | 6,596 B (3.7%) | Compact scene overlay (one 4,588 B unmatched func `func_ov010_0215a190`) |
| `ov011` | 13 / 16 | 4,744 B (78.8%) | Dog tail/animation helper (`/%s.nsbca`, `tail1`–`tail3`) |
| `ov012` | 3 / 8 | 1,780 B (19.1%) | Small scene/event overlay |
| `ov013` | 1 / 1 | 8 B (100.0%) | Stub overlay (identical hash to `ov017`, `ov018`, `ov026`) |
| `ov014` | 4 / 6 | 1,872 B (26.3%) | Event text/dialogue overlay (`/event.bmg`) |
| `ov015` | 4 / 8 | 2,696 B (19.1%) | Skybox / outdoor scene (`VRsky_a`) |
| `ov016` | 6 / 9 | 3,492 B (71.0%) | Mini-scene / lookup table overlay |
| `ov017` | 1 / 1 | 8 B (100.0%) | Stub overlay |
| `ov018` | 1 / 1 | 8 B (100.0%) | Stub overlay |
| **`ov019`** | **234 / 263** | **20,908 B (34.5%)** | Test/room & item physics (`/Field/Test_Room.nsbmd`, `Bwlg_b_a.nsbmd`, `hoop_a.nsbmd`, `Dg_shadow.nsbmd`) |
| `ov020` | 7 / 9 | 1,312 B (65.5%) | Puppy animation/preview (`wink_a.nsbtp`) |
| `ov021` | 2 / 7 | 1,616 B (3.0%) | Clock / RTC screen (`/clock.ncer`, `/clock.ncgr`, `/clock.nclr`) |
| `ov022` | 7 / 12 | 1,676 B (51.8%) | Walk road rendering (`/Field/RD_road_a.nsbmd`, `RD_road_vr.nsbmd`, `RD_block_a/b.nsbmd`) |
| `ov023` | 0 / 0 | 0 B (—) | Empty overlay |
| `ov024` | 2 / 4 | 848 B (17.9%) | Small utility overlay |
| `ov025` | 2 / 7 | 1,800 B (2.9%) | Small scene overlay |
| `ov026` | 1 / 1 | 8 B (100.0%) | Stub overlay |
| `ov027` | 3 / 6 | 1,376 B (20.6%) | Small utility overlay |
| `ov028` | 37 / 51 | 7,812 B (34.9%) | Input/joy test (`JoyTestBlockData`) |
| `ov029` | 5 / 7 | 1,176 B (62.9%) | Small utility overlay |

---

## 6. Unmatched Functions Catalog & Implications for M2.1

Across the entire binary, **1,241 functions (721,606 bytes)** remain unmatched:

### Size Distribution
| Function Size | Count | Total Bytes |
|---|---:|---:|
| `< 256 B` | 422 | 49,970 B |
| `256 – 511 B` | 366 | 134,992 B |
| `512 – 1,023 B` | 267 | 193,692 B |
| `1,024 – 2,047 B` | 136 | 186,472 B |
| `2,048 – 4,095 B` | 42 | 109,684 B |
| `>= 4,096 B` | 8 | 46,796 B |

### Top Unmatched Modules (by unmatched bytes)
1. `main`: 737 funcs (483,516 B) — note ~100 of these are NitroSDK/MSL/NNS (replaced by PC shims), leaving **~637 unmatched game-logic functions (~421 KB)** in `main`.
2. `ov003`: 171 funcs (70,856 B)
3. `ov005`: 61 funcs (30,016 B)
4. `itcm`: 40 funcs (25,582 B)
5. `ov004`: 58 funcs (24,828 B)
6. `ov006`: 35 funcs (20,308 B)
7. `ov019`: 29 funcs (13,688 B)
8. `ov007` (Bark Mode — skippable on PC): 28 funcs (13,532 B)

### Largest Individual Unmatched Functions
- `func_01ffb34c` (`itcm`, 9,644 B)
- `func_0203ec80` (`main`, 8,648 B)
- `func_020ddd58` (`main`, 5,940 B)
- `func_020327bc` (`main`, 5,176 B)
- `func_ov010_0215a190` (`ov010`, 4,588 B)
- `func_021231f4` (`main`, 4,372 B)
- `func_020208f4` (`main`, 4,308 B)
- `func_020399e8` (`main`, 4,120 B)

### Key Takeaways for M1.2 – M2.1
1. **Clean Shim Boundary:** NitroSDK (`0x02000B48–0x02002E47`, `0x02063900–0x0207097F`, `0x0207ED20–0x02088EFF`) and MSL (`0x0205AD2C–0x020638FF`) sit in cleanly delineated address ranges. Shimming the ~296 called SDK functions directly on PC removes ~137 KB of DS-specific code and hardware register pokes from the porting scope.
2. **Overlay Architecture Is PC-Friendly:** Because every overlay is invoked through a single central runner (`func_02002e60`), on PC we can compile all 30 overlays statically into the executable and replace `FS_LoadOverlay`/`FS_UnloadOverlay` with no-ops (while keeping per-overlay `.bss` reset semantics on load).
3. **Unmatched Code Strategy (M2.1):** With 85.6% of functions already matched to C (and all boot/init/main-loop functions matched), we can reach early boot (`NitroMain` → NitroFS → init) using matched C + shims first, then bridge the ~1,100 remaining non-SDK unmatched functions via AOT lifting (`references/ndsrecomp`) or targeted C decompilation.
