# Working on Nintendogs Decrypted

Everything a contributor needs to get oriented quickly. Keep this file current. [ROADMAP.md](ROADMAP.md) tracks milestones and the exact next task.

## What this is

A native C/C++ PC port of **Nintendogs (Nintendo DS)** starting with **Dachshund & Friends (USA, `ADGE`)**, targeting native **16:9 widescreen**, **60 FPS**, and built-in **Archipelago** multiworld support (`nintendogs.apworld` + in-game native client).

Players supply their own legally dumped `.nds` ROM; the native executable reads assets directly from it at runtime (matching the `ctr-decrypted` model).

## Repository layout

| Path | Contents |
|---|---|
| `game/` | Portable C/C++ game code derived from `liolu/nintendogs` (`ADGE`) |
| `include/nitro/` | Clean-room PC headers shimming Nintendo DS Nitro SDK APIs |
| `platform/` | PC platform layer (windowing, OpenGL/Vulkan DS 3D GX + 2D renderer, NitroFS ROM reader, audio, mic, touch, RTC) |
| `ap/` | Native C++ Archipelago client integration (compiled when `-DNINTENDOGS_AP=ON`) |
| `apworld/` | Archipelago Python world (`nintendogs.apworld`), options, logic, and `pytest` suite |
| `assets/` | Gitignored directory for user-supplied retail `.nds` ROMs |
| `references/` | Gitignored local clones of upstream reference repos (`python tools/fetch_references.py`) |
| `docs/` | Architecture (`ARCHITECTURE.md`), upstream reference guide (`REFERENCES.md`), and subsystem docs |
| `site/` | GitHub Pages player hub (setup guide, YAML generator) |
| `tests/` | Host unit tests (CTest for C/C++, pytest for `apworld/`) |
| `tools/` | Maintenance & helper scripts (`fetch_references.py`, `check_public_metadata.py`) |
| `vendor/` | Vendored third-party open-source C/C++ libraries |
| `.githooks/` | Local Git hooks (`commit-msg`, `pre-push`) enforcing human-only public metadata |

## First-time setup

1. **Install the Git hooks** once after cloning:
   ```sh
   git config core.hooksPath .githooks
   ```
2. **Fetch local reference repositories** into `references/`:
   ```sh
   python tools/fetch_references.py
   ```
   This clones `liolu/nintendogs`, `RetroPortingToolKit/ndsrecomp`, and `pruefsumme/widemelon` into `references/` (gitignored). See [docs/REFERENCES.md](docs/REFERENCES.md) for how each is used.
3. **Place your retail ROM** (for local runtime/extraction testing) in `assets/nintendogs-dachshund-usa.nds`.

## Publication rules and hooks

All public branch names, commit messages, author/committer identities, PR titles/bodies, releases, and tracked files must keep human attribution only. Before publishing text (PR titles, release notes, etc.), verify with:

```sh
python tools/check_public_metadata.py --text "Your title or body"
```

Keep local workspace instruction files (`AGENTS.md`, `CLAUDE.md`, `.claude/`) untracked.

## Never commit Nintendo IP

Retail ROMs, BIOS dumps, extracted assets, and copyrighted Nintendo SDK files must stay gitignored and local:
- `*.nds`, `*.srl`, `*.bin`, `*.rom`, `*.sav`, `*.dsv`
- `*.narc`, `*.nsbmd`, `*.nsbtx`, `*.nsbca`, `*.nsbtp`, `*.nsbta`, `*.nsbma`, `*.sdat`
- Everything under `assets/` except `assets/README.md`
- Never copy copyrighted Nintendo Nitro SDK headers verbatim into `include/nitro/`; implement clean-room C/C++ shims matching the API signatures used by the game.

## Building and testing

Vanilla native build:
```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

Archipelago native build:
```sh
cmake -S . -B build-ap -DNINTENDOGS_AP=ON
cmake --build build-ap
```
