# Changelog

All notable changes to MaxiDisc are documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0/).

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
