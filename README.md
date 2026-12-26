# Nintendogs Decrypted

A native PC port of **Nintendogs (Nintendo DS, 2005)** with the [Archipelago](https://archipelago.gg) multiworld randomizer built in, targeting native **16:9 widescreen** and **60 FPS**.

- **No emulator required for players:** compiled natively in C/C++, building on the [liolu/nintendogs](https://github.com/liolu/nintendogs) decompilation alongside a PC Nitro SDK and DS 3D/2D graphics layer.
- **Bring your own ROM:** this repository contains no retail game assets or ROMs. Players supply their own legally dumped Nintendo DS ROM (**Nintendogs: Dachshund & Friends, USA `ADGE`** first, with other editions planned).

> **Status:** Early bring-up (Milestone 0 — project scaffold, architecture, and reference setup). See [ROADMAP.md](ROADMAP.md) for the milestone plan and current next tasks, and [DEVELOPMENT.md](DEVELOPMENT.md) to start contributing.

## Planned Features

- **Native PC executable** (Windows, Linux, macOS) with zero external emulator configuration.
- **Native 16:9 / ultrawide 3D rendering** with clean, un-stretched 2D UI and flexible dual-screen / single-screen PiP layouts.
- **60 FPS mode** (decoupled rendering/interpolation or 60 Hz simulation patching over the original 30 FPS DS target).
- **Mouse-to-touch & PC microphone support**, plus an optional button/menu fallback for voice commands and tricks for players without a microphone.
- **Built-in Archipelago multiworld client** with in-game connection setup, room chat, hints, and **Play Solo** mode.
- **Real-time clock (RTC) controls** (optional time-skip / fast-forward for Archipelago pacing) and automatic save backups.

## Contributing & Development

See [DEVELOPMENT.md](DEVELOPMENT.md) for repository layout, publication rules, Nintendo IP guidelines, and how to fetch the local reference repositories (`python tools/fetch_references.py`).

See [ROADMAP.md](ROADMAP.md) for the ordered milestone checklist and [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) for the technical design.

## License

MIT — see [LICENSE](LICENSE). This project is an independent clean-room porting effort and is not affiliated with or endorsed by Nintendo.
