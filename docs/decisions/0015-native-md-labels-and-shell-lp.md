# 0015: Native C++/Qt MiniDisc label engine and shell `lp` printing

## Context

The user has a separate Python tool (`md-labeler`) that picks albums from a music folder, renders
print-ready 2-page PDF sticker sheets (5 hand-cut labels per album: 37×54 mm chamfered disc,
58.5×3.5 mm disc spine, 70×50 mm slipcase front and back, 60×3.5 mm slipcase spine, plus crop marks
and a 100 mm calibration ruler), and prints them via CUPS `lp`. They want that functionality built
into `music-md-manager`, with folder selection, an in-app PDF preview, and the exact shell `lp` print
command so CUPS never rescales the sheet.

## Evidence

- `md-labeler`'s core logic is ~1,100 lines of deterministic Python across geometry, MaxRects
  bin-packing, WCAG contrast/palette styling, label painting, and `lp` invocation.
- Wrapping `md-labeler` as an external CLI would add a Python 3.12 + `uv` + AGPL-3.0 `PyMuPDF`
  runtime dependency and duplicate tag reading (`mutagen` vs `TagLib`), cover loading, and MusicBrainz
  fetching.
- `music-md-manager` already links `Qt6::Gui` (in `src/ui/`), which provides `QPdfWriter`,
  `QPainter`, `QFontDatabase`, and `QImage`. Drawing onto a `QPainter` in mm coordinates produces both
  exact-size vector PDFs (via `QPdfWriter`) and 1:1 raster previews (via `QImage`) from one painter
  with zero new third-party libraries.
- CUPS defaults to `print-scaling=auto`, which shrinks full-page PDFs by ~3% even when viewers (such
  as Okular) or Qt print dialogs are set to "Actual size". Running `lp` directly with
  `-o media=<Letter|A4> -o print-scaling=none -o fit-to-page=false` was verified on the user's Canon
  G600 to keep the 100 mm ruler exact.

## Decision

- **Native C++/Qt port, keeping `mmm_core` GUI-free:**
  - `src/core/` holds `LabelGeometry`, `LabelLayout` (MaxRects with 90° rotation), `LabelStyle`,
    `LabelFolderScanner` (using `TagReader`), and `LabelPrinter` (`QProcess` for `lpstat` / `lp`).
    All are tested headless without a display or real printer.
  - `src/ui/` (which already links `Qt6::Gui`) holds `LabelPalette` (`QImage` colour extraction),
    `LabelSheetPainter` (`QPdfWriter` + `QImage` previews), and the `Labels` QML singleton / preview
    image provider.
- **Bundled SIL OFL fonts:** The 5 static TTF families from `md-labeler` (`BarlowCondensed`,
  `IBMPlexSansCondensed`, `BebasNeue`, `CrimsonText`, `SpaceMono`) and their `OFL.txt` license files
  are kept in `assets/fonts/` and embedded via Qt resources so rendered sheets never depend on system
  fonts.
- **True-size printing via shell `lp`:** Printing always runs `lp` through `LabelPrinter` with
  `-o media=<Letter|A4> -o print-scaling=none -o fit-to-page=false` (plus
  `print-color-mode=monochrome` and `ColorModel=Gray` for plain-paper proofs). Never route label
  printing through `QPrinter` or desktop print dialogs.
- **UI placement (L2):** A 4th top-level screen (`4  MD Labels`, `LabelsView.qml`) launched from a
  2×2 grid on `MainMenuView`, defaulting to the Music Library with a one-click Folder Picker source,
  plus cross-screen "Add to MD Labels" context-menu shortcuts in L3.

## Revisit when

- If external PDF viewers or `QPdfDocument` are ever needed to verify exact embedded glyph rendering
  inside the app preview (rather than sharing `LabelSheetPainter` onto `QImage`), link `Qt6::Pdf`
  and rasterize the written PDF directly.
- If the user wants `md-labeler`'s `work/<album>/style.json` + AI curation folder workflow alongside
  in-app styling, add JSON import/export of `LabelStyle` per album folder.
