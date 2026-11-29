# MaxiDisc

A keyboard-first Linux desktop music library manager for lossless collections, USB DAPs, and Sony NetMD MiniDisc hardware. Built with C++20, Qt 6 (Qt Quick/QML), GStreamer, and TagLib.

## Features

- **1 Music Library** — Fast SQLite-backed library scanning and folder watching; Artist / Album / Genre / Playlist browsing with context-aware search (`/`), M3U playlists, tag editing, and MusicBrainz / Cover Art Archive artwork lookup.
- **Playback** — Gapless GStreamer (`playbin3`) playback with play queue, ReplayGain, MPRIS2 desktop integration, live spectrum analyser, and spinning MiniDisc transport bar.
- **2 Export (USB & NetMD)** — Automatic UDisks2 USB device detection with per-device sync profiles (transcoding, path templates, cover shrinking, on-device browser) and native Sony NetMD MiniDisc management & recording (SP / LP2 / LP4 via vendored `libnetmd` and `atracdenc`).
- **3 MD Visualizer** — Browse albums and mix discs as physical MiniDisc cases, flip cases to inspect tracklists, and drop cartridges into an interactive 2.5D MiniDisc player mirrored to live playback.
- **4 MD Labels** — Native MiniDisc disc, spine, and slipcase sticker sheet generator (8 albums per 2 US Letter pages, 9 per 2 A4 pages) with multi-page PDF preview, inline per-album crop/font/colour styling, cross-screen "Add to MD Labels" shortcuts, and true-scale CUPS `lp` printing (`-o print-scaling=none -o fit-to-page=false`).
- **Integrations** — ListenBrainz scrobbling (tokens stored via desktop keyring or `pass`) and Discord Rich Presence.

## Download (Linux x86_64 AppImage)

Prebuilt Linux AppImages are published on the [GitHub Releases](https://github.com/trevoreliot/maxi-disc/releases) page:

```sh
chmod +x MaxiDisc-*-x86_64.AppImage
./MaxiDisc-*-x86_64.AppImage
```

> **Sony NetMD hardware:** To grant your user USB access to a NetMD recorder, install `70-netmd.rules` (attached to each release or at [docs/udev/70-netmd.rules](docs/udev/70-netmd.rules)). See [docs/netmd-setup.md](docs/netmd-setup.md) for details.

## Navigation

Every screen supports both full mouse / right-click menus and keyboard navigation (`1`–`4` jump to screens, `h`/`j`/`k`/`l` or arrows move across panes, `Enter` activates, `Esc` goes back, `/` filters the active pane, `Space` plays/pauses, `a` finds cover art, `e` edits tags, `,` opens the context menu).

## Build from Source

### Requirements

- Linux with CMake ≥ 3.25, Ninja, a C++20 compiler, and `pkg-config` (`ccache` optional)
- Qt ≥ 6.8 (`Core`, `Concurrent`, `DBus`, `Network`, `Sql`, `Gui`, `Widgets`, `Qml`, `Quick`, `QuickControls2`)
- GStreamer ≥ 1.22 (with audio decoder/encoder plugins), TagLib ≥ 2.0, Qt6Keychain
- `libusb-1.0`, `libgcrypt`, and `libsndfile` (for vendored `libnetmd` and `atracdenc`)
- Optional: CUPS (`lp` / `lpstat`) for printing MiniDisc label sheets

### Build & Run

Release build (recommended for daily use):

```sh
cmake --preset release && cmake --build --preset release
./build/release/src/app/maxidisc
```

Install locally (binary, `atracdenc`, desktop entry, icons, CLI tools):

```sh
cmake --install build/release --prefix ~/.local
```

Debug build (ASan/UBSan + `-Werror`) and test suite:

```sh
cmake --preset debug && cmake --build --preset debug
ctest --preset debug
```

## Companion CLI Tools

Built alongside the app under `build/<preset>/tools/`:

- `mmm-scan` — add/list/remove library folders and run or watch scans
- `mmm-tags` — inspect tags and cover art as `TagReader` sees them
- `mmm-play` — minimal terminal player on `mmm::Player`
- `mmm-labels` — generate MiniDisc label PDFs or calibration test sheets and print via `lp`

## Documentation

- [CHANGELOG.md](CHANGELOG.md) — release history
- [docs/PLAN.md](docs/PLAN.md) — roadmap, completed milestones, and follow-ups
- [docs/decisions/](docs/decisions/) — architecture decision records
- [docs/netmd-setup.md](docs/netmd-setup.md) — udev rules and NetMD hardware notes
- [GEMINI.md](GEMINI.md) — project architecture, coding conventions, and AI-assisted development workflow

## License

GPL-3.0-or-later — see [LICENSE](LICENSE). Vendored `third_party/libnetmd` and `third_party/atracdenc` are LGPL-2.1; bundled fonts under `assets/fonts/` are SIL OFL 1.1.
