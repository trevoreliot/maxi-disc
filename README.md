<p align="center">
  <img src="assets/icons/music-md-manager-128.png" alt="MaxiDisc icon" width="96" height="96">
</p>

# MaxiDisc

A keyboard-first Linux desktop music library manager for lossless collections, USB DAPs, and Sony NetMD MiniDisc hardware. Built with C++20, Qt 6 (Qt Quick/QML), GStreamer, and TagLib.

## Features

- **1 Music Library** — Fast SQLite + FTS5 library scanning and folder watching; Artist / Album / Genre / Playlist browsing with context-aware search (`/`), M3U playlists, single- and multi-track tag editing, and MusicBrainz / Cover Art Archive artwork lookup.
- **Playback** — Gapless GStreamer (`playbin3`) playback (FLAC, MP3, WAV, ALAC, AAC, Ogg/Opus) with play queue, ReplayGain, MPRIS2 desktop integration, 24-band LED spectrum analyser, spinning MiniDisc transport bar, and a compact floating portable MiniDisc mini-player (`m` / `Ctrl+M`) with Winamp-style Windowshade mode.
- **2 Export (USB & NetMD)** — Automatic UDisks2 USB device detection with per-device sync profiles (MP3 V0 / 320 CBR transcoding, path templates, 500 px cover shrinking, `.m3u8` playlists, on-device browser) and native Sony NetMD MiniDisc management & recording (SP / LP2 / LP4 via vendored `libnetmd` and `atracdenc`, with encode-while-uploading).
- **3 MD Visualizer** — Browse albums and mix discs as physical MiniDisc cases, flip cases to inspect tracklists, and drop cartridges into an Obsidian & Amber 2.5D portable MiniDisc player mirrored to live playback (with warm amber side OLED and shuttle jog wheel scrubbing).
- **4 MD Labels** — Native MiniDisc disc, spine, and slipcase sticker sheet generator with **Straight-edge** (4 upright albums/page aligned for a 12″ paper cutter, 8 per 2 Letter/A4 pages) and **Compact** (8/Letter, 9/A4) layouts, bundled SIL OFL fonts, multi-page PDF preview, inline per-album crop/font/colour styling, cross-screen "Add to MD Labels" shortcuts, and true-scale CUPS `lp` printing (`-o print-scaling=none -o fit-to-page=false`).
- **Integrations** — ListenBrainz scrobbling (offline queue; tokens stored via desktop keyring or `pass`) and Discord Rich Presence.

## Download (Linux x86_64 AppImage)

Self-contained Linux AppImages (bundling Qt 6, GStreamer audio plugins, and `atracdenc`) are published on [GitHub Releases](https://github.com/trevoreliot/maxi-disc/releases):

```sh
chmod +x MaxiDisc-0.1.3-x86_64.AppImage
./MaxiDisc-0.1.3-x86_64.AppImage
```

Verify the download with the release's `SHA256SUMS.txt` (`sha256sum -c SHA256SUMS.txt`).

> **Sony NetMD hardware:** To grant your user USB access to a NetMD recorder, install `70-netmd.rules` (attached to each release or at [docs/udev/70-netmd.rules](docs/udev/70-netmd.rules)):
> ```sh
> sudo install -Dm644 70-netmd.rules /etc/udev/rules.d/70-netmd.rules
> sudo udevadm control --reload-rules && sudo udevadm trigger
> ```
> See [docs/netmd-setup.md](docs/netmd-setup.md) for recorder notes and troubleshooting.
>
> **KDE Plasma (Wayland) floating Mini-Player:** To keep only the compact mini-player (`MaxiDisc Mini`) floating above other windows on Wayland, import `maxidisc-mini.kwinrules` (attached to each release or at [docs/kwin/maxidisc-mini.kwinrules](docs/kwin/maxidisc-mini.kwinrules)) under **System Settings → Window Management → Window Rules → Import…**. See [docs/mini-player-kde.md](docs/mini-player-kde.md) for details and optional all-desktops pinning.

## Navigation

Every screen supports both full mouse / right-click menus and keyboard navigation (`1`–`4` jump to screens, `h`/`j`/`k`/`l` or arrows move across panes, `Enter` activates, `Esc` goes back, `/` filters the active pane, `Space` plays/pauses, `m` / `Ctrl+M` toggle the floating mini-player, `a` finds cover art, `e` edits tags, `i`/`I` send to device, `,` opens the context menu).

## Build from Source

### Requirements

- Linux with CMake ≥ 3.25, Ninja, a C++20 compiler, and `pkg-config` (`ccache` optional)
- Qt ≥ 6.8 (`Core`, `Concurrent`, `DBus`, `Network`, `Sql`, `Gui`, `Widgets`, `Qml`, `Quick`, `QuickControls2`)
- GStreamer ≥ 1.22 (with audio decoder/encoder plugins), TagLib ≥ 2.0, `zlib`, Qt6Keychain
- `libusb-1.0`, `libgcrypt`, and `libsndfile` (for vendored `libnetmd` and `atracdenc`)
- Optional: CUPS (`lp` / `lpstat`) for printing MiniDisc label sheets; `dbus-run-session` for MPRIS/UDisks2 tests

### Build & Run

Release build (recommended for daily use):

```sh
cmake --preset release && cmake --build --preset release
./build/release/src/app/maxidisc
```

Install locally (binary, `atracdenc`, desktop entry, icons, metainfo, CLI tools):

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
- [docs/PLAN.md](docs/PLAN.md) — roadmap, shipped milestones, and open follow-ups
- [docs/decisions/](docs/decisions/) — architecture decision records
- [docs/netmd-setup.md](docs/netmd-setup.md) — udev rules and NetMD hardware notes
- [docs/mini-player-kde.md](docs/mini-player-kde.md) — compact mini-player usage and KDE Wayland KWin window rule
- [GEMINI.md](GEMINI.md) — project architecture, coding conventions, and development workflow

## License

GPL-3.0-or-later — see [LICENSE](LICENSE). Vendored `third_party/libnetmd` and `third_party/atracdenc` are LGPL-2.1; bundled fonts under `assets/fonts/` are SIL OFL 1.1.
