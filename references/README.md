# Reference Repositories (Local Clones)

Everything inside `references/` except this file is gitignored. Run:

```sh
python tools/fetch_references.py
```

to clone or update the upstream reference repositories used during porting:

- `references/liolu-nintendogs/` — [liolu/nintendogs](https://github.com/liolu/nintendogs): matching C decompilation of *Nintendogs* (NDS). Primary source for game logic, structs, data tables, and function signatures.
- `references/ndsrecomp/` — [RetroPortingToolKit/ndsrecomp](https://github.com/RetroPortingToolKit/ndsrecomp): ARM9/ARM7 AOT static recompiler for Nintendo DS. Reference for handling unmatched functions and Nitro hardware bring-up.
- `references/widemelon/` — [pruefsumme/widemelon](https://github.com/pruefsumme/widemelon): `melonDS` fork with native 16:9 / 32:9 DS 3D viewport expansion. Reference for DS 3D GX rendering, widescreen projection, and DS hardware semantics.

See [docs/REFERENCES.md](../docs/REFERENCES.md) for detailed notes on how each reference is used.
