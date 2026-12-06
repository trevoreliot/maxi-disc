# Changelog

All notable changes to MaxiDisc are documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0/).

## [0.1.3] - 2026-12-05

Adds a **Straight-edge** 4-up guillotine layout mode to **4 MD Labels** optimized for a 12-inch paper cutter (Issue #4), fixes **Main Menu** tile/icon scaling on small windows (Issue #3), and adds a **ListenBrainz** token storage picker with session-only mode and locked-store recovery (Issue #1).

### Added

- **Straight-Edge MD Label Sheet Layout** (`LabelLayout`, `LabelSheetPainter`, `LabelsView`, `mmm-labels`)
  - New **Straight-edge** layout mode (default) alongside **Compact** (MaxRects) in the MD Labels preview toolbar and `mmm-labels --layout <straight-edge|compact>`.
  - Places 4 upright (`0°`), self-contained albums per page on both US Letter and A4 (8 albums per 2 pages): 2×4 `CaseFront` + `CaseBack` grid on the top-left, 2×4 `CaseSpine` + `DiscSpine` grid directly below with collinear left cut edges, and a 1×4 `Disc` column on the right so all 6 vertical Case/Disc cuts run cleanly edge-to-edge without crossing other bleed boxes.
  - Extends 4 mm outer page-margin registration marks for unobstructed Stage-1 guillotine cuts (top/bottom for vertical cuts, left margin for Case/Spine rows, right margin for Disc rows) while keeping the full 1 mm bleed and 3 mm gutter marks.
- **ListenBrainz Token Storage Picker & Unlock Recovery** (`SecretStore`, `Scrobbler`, `ListenBrainzDialog`)
  - Added a **Token storage** selector (`Auto`, `System keyring`, `pass`, and `Session only`) with live availability detection and safe live migration when switching backends.
  - Split `Unlocking` and `Locked` states out of `Expired` so a cancelled keyring/`pass` prompt surfaces the actual store error with a one-click **Unlock** button alongside storage switching, token entry, and **Disconnect**.

### Fixed

- **Main Menu Tile & Icon Scaling on Small Windows** (`MainMenuView`, `MenuTile`, `MenuIcon`)
  - Removed rigid tile (`220×170`) and icon (`80 px`) minimum sizes, anchored tile numbers top-left, scaled padding/typography/illustrations smoothly with tile size, clamped `MenuIcon` scale to `≥ 0`, and collapsed subtitles and icons cleanly on very small windows so content never overflows its card box.

## [0.1.2] - 2026-12-02

Refines the **3 MD Visualizer** deck layout so the MiniDisc slipcase and tracklist make better use of widescreen space while keeping the virtual portable MiniDisc player compact.

### Changed

- **Enlarged MD Visualizer Slipcase & Tracklist** (`MdDeck`, `MdCaseStage`, `MdCaseFront`, `MdCaseBack`)
  - Lays out the slipcase stage and virtual MiniDisc player side by side whenever the deck is wide enough (falling back to stacked only in narrow slots such as `960×600` with Queue open), grouped cleanly on wide 1080p/1440p displays.
  - Raised the slipcase size ceiling to 440 px while capping the portable MD player at its steady scale (`bodyH ≤ 256 px`), with smooth cartridge size interpolation during insert/eject flight.
  - Upgraded spacious slipcase front/back typography (15 px heading, 13 px tracklist rows, 28 px row height, header divider, as-needed vertical scrollbar, and track-aligned ruled paper lines on mix discs) and prevented action button truncation on narrow windows.

## [0.1.1] - 2026-12-01

Adds the **Compact Floating Mini-Player** (Issue #2 / M17), upgrades the portable MiniDisc player to a flagship **Obsidian & Amber** finish across both the mini-player and MD Visualizer, and turns the jog barrel into a live track-scrubbing shuttle wheel.

### Added

- **Compact Floating Mini-Player (`MaxiDisc Mini`)**
  - Toggle from the main window via **`m`** (outside Export view), **`Ctrl+M`** (from any screen), the transport bar icon button, or **☰ → Compact mini-player**; swaps cleanly with the main window and restores via `Esc` / `m` / `Ctrl+M` or the Expand button (`×` quits).
  - **Portable MiniDisc player mode:** floats the MD Visualizer's physical portable MD player on a frameless transparent draggable window (`Window.startSystemMove()`, `Qt.WindowStaysOnTopHint` on X11, distinct title `MaxiDisc Mini` with `transientParent: null` for independent KWin matching).
  - **Winamp-style Windowshade mode:** double-click the lid, click the shade button, or press `s` to collapse to a 384 × 34 px single-row transport + LCD bar; animations and GStreamer spectrum analysis pause automatically whenever shaded, minimised, or hidden.
  - **KDE Plasma Wayland support:** documented KWin Window Rule guide (`docs/mini-player-kde.md`) and ready-to-import `docs/kwin/maxidisc-mini.kwinrules` (also attached to GitHub Releases) to keep only the mini-player floating above other windows.
- **Shuttle Jog Wheel Track Scrubbing**
  - Scroll or vertically drag the knurled jog barrel on the portable MiniDisc player to seek (±5 s per notch, with live time preview on the side OLED and animated knurling); clicking top / middle / bottom triggers Previous / Play-Pause / Next.

### Changed

- **Obsidian & Amber Portable MD Player Finish** (`MdPlayer` & `MdSideLcd`)
  - Upgraded the portable MiniDisc player in both `3 MD Visualizer` and the floating mini-player with a brushed magnesium lid frame, silver-beveled smoked-glass viewing window with glass glint, mirror-chrome seam rail, domed bezel keys, brushed-aluminum split rocker (`■` / `❚❚`) with live amber play LED, glowing amber status LED, warm amber-orange side OLED with micro battery icon, and `MAXIDISC` / `PCM / ATRAC DIGITAL` micro-silkscreen accents.
- **MPRIS Raise** now raises whichever window is currently active (mini-player or main window).

## [0.1.0] - 2026-11-29

First public release of **MaxiDisc** (Linux x86_64 AppImage & source build).

### Highlights

- **1 Music Library**
  - Fast SQLite + FTS5 library scanner and live folder watcher for large lossless collections.
  - Artist, Album, Genre, and Playlist browsing with context-aware search (`/`), M3U playlist import/export, single- and multi-track tag editing, and MusicBrainz / Cover Art Archive cover lookup & embedding.
- **Playback & Desktop Integration**
  - Gapless GStreamer (`playbin3`) playback for FLAC, MP3, WAV, ALAC, AAC, and Ogg/Opus with ReplayGain, play queue, MPRIS2 media keys, real-time 24-band LED spectrum analyser, and spinning MiniDisc transport bar.
  - Full Vim-style keyboard navigation (`1`–`4`, `h`/`j`/`k`/`l`, `Enter`, `Esc`, `/`, `Space`, `,`) alongside mouse & right-click context menus across every screen.
- **2 Export (USB DAP & Sony NetMD MiniDisc)**
  - Automatic UDisks2 USB volume detection with per-device profiles, incremental manifest-tracked mirroring, MP3 V0 / 320 CBR transcoding, 500 px cover shrinking, `.m3u8` playlists, and a read-only on-device browser.
  - Native Sony NetMD MiniDisc management and recording (SP, LP2, LP4 via vendored `libnetmd` and `atracdenc`) with concurrent encode-while-uploading, track/disc/group titling, reordering, deletion, and disc wiping.
- **3 MD Visualizer**
  - Browse albums and mix discs as physical MiniDisc slipcases coloured from their artwork, pull cases out and flip to inspect tracklists, and drop cartridges into an interactive 2.5D portable MD player mirrored to live playback.
- **4 MD Labels**
  - Native MiniDisc disc, spine, and slipcase sticker sheet generator (8 albums per 2 US Letter pages, 9 per 2 A4 pages) with bundled SIL OFL fonts, multi-page PDF preview, inline per-album crop/font/colour styling, cross-screen "Add to MD Labels" shortcuts, and true-scale CUPS `lp` printing.
- **Online Services**
  - ListenBrainz scrobbling with offline queue and desktop keyring / `pass` token storage.
  - Discord Rich Presence ("Listening" status).
- **Packaging**
  - Application icon, `.desktop` / AppStream metadata, CMake install rules, and self-contained Linux x86_64 AppImage builds.

### Notes for Linux Users

- **NetMD USB permissions**: To access a Sony NetMD recorder without root, install the attached `70-netmd.rules` file:
  ```sh
  sudo install -Dm644 70-netmd.rules /etc/udev/rules.d/70-netmd.rules
  sudo udevadm control --reload-rules && sudo udevadm trigger
  ```
- **MD Labels printing**: Direct printing invokes system CUPS `lp` (`-o print-scaling=none -o fit-to-page=false`). Save PDF works without CUPS.
