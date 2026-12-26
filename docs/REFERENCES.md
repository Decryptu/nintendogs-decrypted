# Upstream References

Local clones of the key upstream repositories live in `references/` (gitignored). Run:

```sh
python tools/fetch_references.py
```

to clone or update all of them.

## Reference Repositories

### 1. `liolu/nintendogs` → `references/liolu-nintendogs/`
- **URL:** https://github.com/liolu/nintendogs
- **What it is:** Matching C decompilation of *Nintendogs* (Nintendo DS) using `dsd` and `mwccarm`.
- **Status (ADGE — Dachshund & Friends, USA):** ~58.54% code matched (7,369 / 8,610 functions), 100% data matched. Other editions/regions are scaffolded under `versions/`.
- **How we use it:** Primary source for porting game logic, structs, data tables, overlays, and identifying Nitro SDK calls and Archipelago hook points.

### 2. `RetroPortingToolKit/ndsrecomp` → `references/ndsrecomp/`
- **URL:** https://github.com/RetroPortingToolKit/ndsrecomp
- **What it is:** Ahead-of-Time (AOT) ARM9/ARM7-to-C static recompiler toolkit for Nintendo DS.
- **How we use it:** Reference for lifting unmatched ARM9 functions to C during bring-up and for DS hardware/bootstrap patterns.

### 3. `pruefsumme/widemelon` → `references/widemelon/`
- **URL:** https://github.com/pruefsumme/widemelon
- **What it is:** `melonDS` fork with native 16:9 / 32:9 DS 3D viewport expansion while preserving 2D layers and HUD proportions.
- **How we use it:** Reference for DS 3D GX command semantics, texture decoding, 2D/3D compositing, and clean widescreen viewport projection.

## Other Useful External References

- **GBATEK (Nintendo DS Technical Info):** https://problemkaputt.de/gbatek.htm — authoritative hardware reference for DS 3D GX commands, 2D engine, NitroFS, DMA, sound, and touch/mic registers.
- **Archipelago:** https://github.com/ArchipelagoMW/Archipelago — core multiworld framework and `apworld` specification.
- **CTR Decrypted:** https://github.com/Decryptu/ctr-decrypted — sibling native port with built-in Archipelago client, Play Solo, 60 FPS, and widescreen UX conventions.
