# GEMINI.md

**MaxiDisc** (`maxidisc` binary; internal app/org/desktop id `music-md-manager` for stable DB,
settings, keyring, and `pass` paths). Music library manager with playback, tagging, artwork,
USB DAP sync, Sony NetMD MiniDisc upload, 2.5D MD Visualizer, and MD sticker label printing.
C++20 + Qt 6 Qt Quick/QML, Linux only. GPL-3.0-or-later.

**The roadmap is `docs/PLAN.md`. Read it first.** Work ONE milestone or GitHub issue per session.
A milestone is done only when its "Done when" criteria pass AND the user has run its "User test".
Then tick the box, commit, and stop. Put new ideas or scope creep under "Follow-ups" in
`docs/PLAN.md` (or a GitHub issue) instead of expanding the current task.

## Build & test

```sh
cmake --preset debug            # Debug + ASan/UBSan + QML debug, Ninja, build/debug
cmake --build --preset debug
ctest --preset debug            # 46 tests: unit, Qt Quick, app smoke, qmllint
./build/debug/src/app/maxidisc

cmake --preset release && cmake --build --preset release   # RelWithDebInfo, no sanitizers/QML debug
ctest --preset release
```

Done-when gate: debug preset builds with **zero warnings** (`-Werror` is on), `ctest --preset debug`
is fully green (check exit code, never grep output for "passed"), and `qmllint` is clean. Also run
`ctest --preset release` when touching playback, threading, or build/packaging.

## Layout

- `src/core/` — `mmm_core` static lib. **C++ and Qt Core only (plus Sql/Network/DBus/Concurrent).
  No QML, no Gui.** Must stay testable headless. Namespace `mmm`.
- `src/ui/` — `mmm_labelrender` (QtGui PDF/preview renderer + bundled SIL OFL fonts) and `mmm_ui`
  QML module (URI `MusicMdManager`, `DEPENDENCIES QtQuick`). C++ models/bridges exposed via
  `QML_ELEMENT` / `QML_SINGLETON`; QML files under `src/ui/qml/`.
  - Singletons & image providers constructed **before** the QML engine (`src/app/main.cpp` and
    `tests/qml/tst_qml.cpp`'s `Setup`): `Library`, `Playback`, `ListenBrainz`, `Discord`, `Desktop`,
    `Devices`, `Sync`, `OnDevice`, `MiniDisc`, `SendToDevice`, `SpineColors`, `Labels`; image
    providers `"cover"`, `"coverround"` (`CoverImageProvider`), and `"labelpreview"`
    (`LabelPreviewProvider`).
  - Shell (`Main.qml`): `TopChrome` header, `StackLayout` of persistent screens (`MainMenuView`,
    `LibraryView`, `ExportView`, `VisualizerView`, `LabelsView`), docked `QueuePanel`, and
    `TransportBar` footer (`Main.minimumWidth` 960).
  - Keyboard (`keyrouter.cpp`): `KeyRouter` is the **one** place keys are bound (window event filter
    → actions). `Main.handleAction()` routes global actions and delegates pane movement to the queue
    or active screen. Don't add QML `Shortcut`s or `Keys` handlers for navigation. **Popups must
    take focus (`focus: true`)** (opt in to routed keys with `routeKeys: true`).
  - `Theme` (C++ QML singleton): colours, spacing, radii, font sizes — use tokens, never literals.
    `Main.qml` maps `Theme` onto the window `palette` for Fusion controls.
  - Read-side SQL lives in core `LibraryQuery`; list models load off the UI thread via
    `Library::runQuery()` (each pool thread owns its own `Database`).
  - Detailed designs & ADRs live in `docs/decisions/` and `docs/plans/`.
- `src/app/` — `main.cpp` only (builds `maxidisc`, embeds multi-size PNG icons from `assets/icons/`).
  Uses `QApplication` (Widgets) solely so Plasma provides native KDE file dialogs.
- `assets/` — `assets/icons/` (SVG master + 16–512 px PNGs) and `assets/fonts/` (bundled SIL OFL).
- `packaging/` — `music-md-manager.desktop`, `music-md-manager.metainfo.xml`, `AppRun`, and
  `build-appimage.sh`.
- `.github/workflows/release.yml` — builds, tests, packages, and smoke-tests
  `MaxiDisc-<ver>-x86_64.AppImage` on `ubuntu-24.04` (Qt 6.8.3 + static hidden-visibility TagLib 2.0
  with `TRACE_IN_RELEASE=ON` + QtKeychain), creating a draft GitHub Release on `v*` tags.
- `tools/` — companion CLIs (`mmm-play`, `mmm-tags`, `mmm-scan`, `mmm-labels`) and
  `tools/dev/catch-stall.sh` (re-runs a test 3-at-a-time and dumps gdb thread backtraces on hang).
- `tests/` — `tests/core/` (`QTEST_GUILESS_MAIN`), `tests/ui/` (models/providers + shared
  `fixturelibrary.h`), `tests/qml/` (`tst_qml` Qt Quick Test; only `Kid A/01.flac` exists on disk —
  tests editing its tags must restore them; `MMM_SCREENSHOT_DIR=/tmp/x ./build/debug/tests/tst_qml`
  saves PNGs to inspect UI changes).
- App dev flags: `--database FILE`, `--no-scan`, `--no-mpris`, `--no-devices`, `--quit-after-load`,
  and hidden `--screenshot FILE [--screenshot-delay MS]`.

## Conventions & invariants

- **Strict flags**: live on `mmm_build_flags` (link `PRIVATE` into every target we own). Fix warnings;
  never weaken flags locally (`-DMMM_WERROR=OFF` is only for CI on older Qt headers).
- **Qt macros & strings**: `QT_NO_KEYWORDS` (`Q_SIGNALS`/`Q_SLOTS`/`Q_EMIT`); `QT_NO_CAST_FROM_ASCII`
  (`QStringLiteral`/`QLatin1Char`/`QLatin1StringView`). RAII everywhere; no owning raw pointers
  outside Qt parent/child ownership. SPDX `GPL-3.0-or-later` on every source file.
- **Background work**: scan, fetch, copy, transcode, MD upload, and network run on `QThreadPool` /
  worker threads; results return via queued signals. Workers never touch QML objects.
- **Secrets**: ListenBrainz tokens and Discord app IDs are runtime-only. **Never commit them.**
- **Qt 6.8 & GStreamer 1.24 compatibility (CI / AppImage baseline)**:
  - Don't rely on Qt 6.10+ string overloads (`QString + QStringView`, `QString + u' '`); use `.mid()`
    or `QLatin1Char`.
  - Keep `DEPENDENCIES QtQuick` on `qt_add_qml_module`; don't combine `property real x: 0` with
    `NumberAnimation on x` (use a standalone `NumberAnimation { target: ...; property: "x" }`).
  - When clearing focus from a `TextField` inside `ApplicationWindow`, set `field.focus = false`
    before `root.contentItem.forceActiveFocus()` (Qt 6.8 `FocusScope` keeps focus on the field
    otherwise).
  - `QCollator` falls back from `QLocale::C` to `QLocale(QLocale::English, QLocale::UnitedStates)`
    so numeric sorting works under `C.UTF-8`.
  - Don't bundle `libgsttaglib.so` in the AppImage (on Ubuntu 24.04 it pulls TagLib 1.13 `libtag.so.1`).
- **Playback & GStreamer**:
  - Every playback/queue command goes through `PlaybackController` (no playback logic in QML).
  - `Player` wraps `detail::PlayerEngine` (`src/core/playerengine.*`), which owns `playbin3` on its
    own thread (`docs/decisions/0001`). **No GStreamer call on the caller's thread.** Events carry
    the stream epoch; unacked commands (3 s) or stalled starts (6 s) replace the engine (abandoned
    engines are never joined while stuck).
  - On GStreamer errors, `PlayerEngine::rebuildPipeline()` tears down `playbin3`, bumps
    `m_busGeneration`, and creates a fresh `playbin3` (GStreamer 1.24 `uridecodebin3` can keep a
    failed source URI across `GST_STATE_NULL`). Never pass `nullptr` to `playbin3`'s `uri`.
  - Gapless: `about-to-finish` runs on a streaming thread (mutex); first `STREAM_START` is the
    current track; `stop()` restores `uri`; never queue the current URI as its own next; pass all
    upcoming tracks to `setUpcomingSources()`; **never change pipeline state while handling
    `STREAM_START`/advance** (defer corrections via `PlaybackController::deferCorrection`).
- **Database**: one `mmm::Database` per thread. Schema is currently **v7**; changes must **append**
  a migration step in `kMigrations` (`database.cpp`), never edit a released step. Write methods use
  `SAVEPOINT`s; call `finish()` on `RETURNING` queries before `RELEASE`.
- **Scanner**: runs on a pool thread with its own `Database`; never deletes tracks after an
  interrupted walk or for an unmounted library root. `file_mtime` is in milliseconds.
- **QML & moc gotchas**: no `import MusicMdManager` inside `src/ui/qml/`; `TestCase` needs
  `visible: true` for mouse events; no `qsTr("%n item(s)")` plurals (no translations loaded); use
  `.includes(x)` instead of `.indexOf(x)` on `QStringList` (avoids `-Wconversion` in qmlcachegen);
  no raw string literals (`R"(...)"`) inside Qt Test macros or containing `//` in moc-parsed files;
  wait for `win.active && win.activeFocusItem !== null` before sending real keys in QML tests.
- **Test isolation**: tests never touch real libraries, hardware, keyrings, `pass`, Discord, or the
  internet (`ctest` sets isolated `XDG_*`, closed local ports for HTTP APIs, empty `pass`/Discord
  dirs; MPRIS and UDisks2 tests run under `dbus-run-session` against fakes; media is generated via
  `tests/core/testmedia.h` — never commit audio files; player tests use `fakesink sync=true`).
  New executables must call `mmm_add_sanitizer_defaults()`. Run the app on a real display as part
  of each milestone's user test (offscreen tests miss GPU/Wayland issues).
