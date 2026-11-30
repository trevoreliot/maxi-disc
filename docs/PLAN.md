# MaxiDisc — Build Plan

Work ONE milestone (or GitHub issue) per session. A milestone is done only when its "Done when"
criteria pass (debug build with zero warnings, `ctest --preset debug` green, `qmllint` clean) and
the user has run its "User test". Tick the box, commit, then stop. Capture new ideas under
"Follow-ups" (or as a GitHub issue) rather than expanding the active milestone.

## Scope

**Shipped (v0.1.0)**
- Library: watch folders, read/edit tags, browse by artist / album / genre / playlist, context-aware search, M3U import/export
- Playback: FLAC, MP3, WAV, ALAC, AAC, Ogg/Opus; gapless; ReplayGain; queue; 24-band LED spectrum analyser; spinning MiniDisc transport bar
- Artwork: embedded or folder art first, then MusicBrainz + Cover Art Archive lookup, saving both `cover.jpg` and embedded art
- USB sync: UDisks2 detection, per-device profiles, MP3 V0 / 320 CBR transcode on sync, 500 px cover shrinking, incremental manifest mirror, `.m3u8` playlists, read-only on-device browser
- MiniDisc: native NetMD via vendored `libnetmd` + `atracdenc` (SP, LP2, LP4), encode-while-uploading, disc/track/group titling, reorder, delete, wipe
- MD Visualizer: interactive 2.5D slipcase pile, flip-to-tracklist case stage, and portable MD player mirrored to live playback
- MD Labels: native C++/Qt vector PDF & preview generator (8/Letter, 9/A4) with bundled SIL OFL fonts, per-album styling/crop, and true-scale CUPS `lp` printing
- Desktop/online & packaging: MPRIS2 media keys, ListenBrainz scrobbling (keyring or `pass`), Discord Rich Presence, app icon, `.desktop`/metainfo, Linux x86_64 AppImage via GitHub Actions

**Out of scope for now**
- MTP phone sync, streaming services, podcasts, lyrics, smart playlists, plugin API
- Windows or macOS builds
- Hi-MD (NetMD only); `netmd-exploits` features (factory mode, track dumping)

## Key Decisions

| Topic | Decision | Reference |
| --- | --- | --- |
| GUI | C++20 + Qt 6 Qt Quick / QML (Fusion + `Theme` tokens; 2.5D shapes for MD Visualizer) | `src/ui/theme.h` |
| Playback | GStreamer 1.x (`playbin3`) on a dedicated `PlayerEngine` thread with stall recovery | `docs/decisions/0001-*` |
| Tag writes | Safe atomic replace (copy + rename) via TagLib 2.x | `docs/decisions/0002-*` |
| Album art | Folder art beats embedded; finder saves 1200 px CAA JPEG to both (skipping shared folders) | `docs/decisions/0003-*` |
| USB devices & sync | UDisks2 over QtDBus; profiles in DB by FS UUID; manifest-tracked mirror | `docs/decisions/0004-*`, `0005-*` |
| NetMD & ATRAC3 | Vendored patched `libnetmd` + `atracdenc` (`third_party/`); Sony MZ-NE410 reference | `docs/decisions/0006-*`, `0007-*`, `docs/netmd-setup.md` |
| Online services | ListenBrainz (`SecretStore` / `pass`); Discord local IPC with user's app ID | `docs/decisions/0008-*`, `0009-*` |
| Analyser & disc | GStreamer `spectrum` (24 log bands, clock-synced) + masked round cover provider | `docs/decisions/0010-*`, `0011-*` |
| MD Labels | Native C++/Qt `QPdfWriter` + bundled SIL OFL fonts + shell `lp` | `docs/decisions/0015-*` |
| Packaging & identity | Display name `MaxiDisc`, binary `maxidisc`, internal id `music-md-manager`; x86_64 AppImage on Ubuntu 24.04 | `.github/workflows/release.yml` |
| Licence | GPL-3.0-or-later (`libnetmd` / `atracdenc` LGPL-2.1; fonts SIL OFL 1.1) | `LICENSE` |

## Architecture

```
┌─────────────────────────────────────────────────────────────────────────┐
│ Qt Quick / QML UI (src/ui)                                              │
│ MainMenu · Library · Export (USB/MD) · MD Visualizer · MD Labels · Queue│
└───────────────────────────────────┬─────────────────────────────────────┘
                                    │ models, Q_PROPERTYs, signals
┌───────────────────────────────────▼─────────────────────────────────────┐
│ Core (src/core) — C++ & Qt Core only (headless-testable)                │
│  Player/Engine   Library/FTS5    Artwork      USB Sync     MiniDisc     │
│  MPRIS/LB/Disc   Scanner/Tags    MB + CAA     Profiles     NetMD/ATRAC  │
│                                               Labels (geometry/lp)      │
└───────┬───────────────┬──────────────┬────────────┬────────────┬────────┘
   GStreamer      SQLite,TagLib   QtNetwork    UDisks2/DBus  libnetmd/usb
   PipeWire/ALSA  file watcher    MB + CAA     GStreamer     atracdenc
```

- Core is unit-testable without a display; long work runs off the UI thread.
- Every playback/queue action goes through `PlaybackController` so UI, MPRIS, and external D-Bus
  clients stay in sync.

## Shipped Milestones (v0.1.0)

- [x] **Phase 1: Foundation** — M0 skeleton, M1 GStreamer playback engine, M2 TagLib reader + SQLite migrations (v1–v7)
- [x] **Phase 2: Library** — M3 scanner & watcher, M4 Library UI & FTS5 search, M5 queue / gapless / ReplayGain / M3U / MPRIS, M5b shell redesign & `KeyRouter` Vim navigation, M6 single/multi-track tag editor
- [x] **Phase 3: Artwork** — M7 MusicBrainz + Cover Art Archive finder & review dialog
- [x] **Phase 4: USB sync** — M8 UDisks2 detection & profiles, M9 manifest sync engine & transcode cache, M9b on-device browser
- [x] **Phase 5: MiniDisc** — M10 NetMD TOC & titling, M11 SP upload, M11b send-to-device shortcuts (`i`/`I`), M12 LP2/LP4 via `atracdenc`, M12b track delete/move/wipe + groups, M12c concurrent encode-while-uploading
- [x] **Phase 6: Online services** — M14 ListenBrainz scrobbling, M14b `pass` token backend, M15 Discord Rich Presence
- [x] **Quality of life** — Q1–Q2 right-click context menus (Library, queue, Export, transport), Q3 24-band LED spectrum analyser, Q4 spinning MiniDisc transport bar, Q5 context-aware left-pane search (`/`)
- [x] **Phase 6b: MD Visualizer** — V1 slipcase pile, V2 take out / flip / cartridge stage, V3 interactive 2.5D portable MD player
- [x] **Phase 6c: MD Labels** — L1 PDF/preview engine & `lp` printer, L2 `4 MD Labels` screen, L3 cross-screen shortcuts & per-album styling
- [x] **Release v0.1.0** — MaxiDisc branding, icon, `maxidisc` binary, `.desktop`/metainfo, CMake install rules, `CHANGELOG.md`, and GitHub Actions Linux x86_64 AppImage workflow

*(Detailed specs for completed milestones live in `docs/plans/`, `docs/decisions/`, and `CHANGELOG.md`.)*

## Upcoming Milestones

- [ ] **M16 Doom Emacs client** — Done when: an Emacs package in `contrib/emacs/` (loadable from
  Doom's `packages.el` via `:recipe` with a local path) uses `dbus.el` to display now playing
  (title, artist, album, position) in a buffer/modeline and controls playback over MPRIS; an
  app-specific D-Bus interface (`org.musicmdmanager.*`) adds queue listing and library search →
  enqueue/play. User test: control playback and queue an album from Doom Emacs without touching the
  app window.
- [ ] **M17 Compact Mini-Player mode** — Done when: a Winamp/MD-deck-inspired compact floating
  mini-player view can be toggled from the main window (`m` key / transport button), showing track
  info, transport controls, spinning MiniDisc, and LED spectrum meter in a frameless draggable
  window (`Window.startSystemMove()`) with `Qt.WindowStaysOnTopHint` (X11) and a distinct window
  title (`MaxiDisc Mini`) + documented KDE KWin window rule for Wayland "Keep Above Others" /
  all-desktops pinning; animations pause when hidden/idle. User test: toggle mini-player on KDE
  Wayland, drag and pin it with a KWin rule, control playback, and toggle back cleanly.
- [ ] **M13 (Optional, deferred) netmd-js extras** — Port device-quirk fixes only if real hardware
  needs them.

## Follow-ups (Open Backlog)

*(Track larger items as GitHub issues; add quick ideas here.)*

- **Playback & Queue**: shuffle mode (+ MPRIS `Shuffle`), persisting queue across restarts,
  drag-to-reorder in queue panel (`PlayQueue::move` exists), MPRIS `TrackList`/`OpenUri`,
  re-tuning spectrum meter floor/ceiling if needed across diverse masters, announcing in-place
  cover art updates mid-track on the transport bar / spinning disc.
- **Library, Tagging & Artwork**: hide lower-quality duplicate formats per album (FLAC over MP3,
  with "show all copies" toggle); "Unknown album" bucket for tracks without `ALBUM`; "appears on"
  artist view; local image file picker & editable search query in Artwork Finder; failed-files
  cache for unreadable files; optional in-place tag edits (`docs/decisions/0002`).
- **USB Sync & NetMD**: "safely remove" (`Drive.PowerOff`) & LUKS unlock; managing profiles of
  unplugged devices; folder `cover.jpg` copy & CRLF `.m3u` option for legacy players; transcode
  cache size limit / clear button; deleting or importing tracks from the On-Device browser;
  streaming PCM into `atracdenc` stdin (avoid large temp WAVs for >3 h tracks); NetMD group
  editing (create/rename/delete) & gapless track-mark recording.
- **UI & Keyboard**: user-configurable `Theme` (NOTIFY signals + QSettings/theme file); keyboard
  browse-mode switcher, `gg`/`G`, `n`/`N`, and key-help overlay; resizable queue panel; animation
  & visual polish pass.
- **Integrations & Packaging**: custom ListenBrainz server URL (Maloja/Koito/self-hosted) + MBIDs
  in listens; Discord album-art URLs once release MBIDs are stored; optional Flatpak / distro
  packages alongside AppImage.
