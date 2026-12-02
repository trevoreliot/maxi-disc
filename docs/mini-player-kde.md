# Compact Mini-Player & KDE Wayland Floating Rule

MaxiDisc includes a compact floating mini-player (`MaxiDisc Mini`) with two views:

- **Portable MiniDisc player mode (default):** floats the MD Visualizer's physical portable MiniDisc player directly on your desktop (transparent frameless window) in an Obsidian & Amber Hi-MD finish — brushed magnesium lid with silver-beveled smoked-glass disc window, mirror-chrome seam rail, glowing amber status LED & warm amber side OLED (battery icon, 2-bar bass/treble level meter, track number, and elapsed / `-remaining` / scrolling title), glossy control bezel (`DISPLAY`, `VOL −/+`, `STOP`, `PAUSE` with play LED, track-scrub shuttle jog wheel, and top `OPEN` slide), and the loaded MiniDisc cartridge spinning visibly inside.
- **Windowshade mode:** collapses to a classic Winamp-style 384 × 34 px single-row transport + LCD bar.

## Opening and controlling the mini-player

- **Toggle from the main window:** press **`m`** (outside the Export screen, where `m` mounts/unmounts USB devices), press **`Ctrl+M`** from any screen, click the mini-player icon on the right end of the transport bar, or open **☰ → Compact mini-player**.
- **Move:** drag anywhere on the MiniDisc player lid/body (or on the Windowshade bar) via `Window.startSystemMove()`.
- **Windowshade mode:** double-click the smoked lid (or Windowshade bar), click the top-right shade button, or press **`s`** to toggle between the portable MD player and the 34 px strip. Animations and spectrum analysis pause automatically while shaded, minimised, or hidden.
- **Physical player controls:**
  - **DISPLAY** (round key) — cycle side LCD between elapsed time, `-remaining` time, and scrolling track title
  - **VOL − / +** (round keys) — step volume down / up
  - **■** / **❚❚** (silver keys) — stop / pause-resume
  - **Shuttle jog wheel** (bottom-left) — scroll wheel or drag vertically to scrub through the track (±5 s per notch, live clock preview on the side OLED); click top / middle / bottom for previous / play-pause / next
  - **OPEN** slide (top-left, or `O`) — stop and pop the lid open; slide again when open/empty to return to the full window
- **Keyboard shortcuts (inside the mini-player):**
  - `Space` — play / pause
  - `Ctrl+←` / `Ctrl+→` — previous / next track
  - `-` / `=` / `+` — volume down / up
  - `O` — OPEN slide (eject / expand)
  - `s` — toggle Windowshade mode
  - `Esc`, `m`, or `Ctrl+M` — return to the full window
- **Window buttons (top-right corner):** Shade (`_`), Return to full window, and Close (`×`, quits MaxiDisc).

## Floating above other windows on KDE Plasma (Wayland)

On **X11**, the mini-player sets `Qt.WindowStaysOnTopHint` and floats above other windows automatically.

On **Wayland**, applications are intentionally not allowed to pin themselves above other windows or across virtual desktops — the compositor owns stacking and desktop placement. MaxiDisc gives the mini-player the distinct window title **`MaxiDisc Mini`** so a single KWin Window Rule applies only to the mini-player (leaving the main MaxiDisc window unaffected).

### Option A: Import the ready-made rule

1. Open **System Settings → Window Management → Window Rules**.
2. Click **Import…** and select [`docs/kwin/maxidisc-mini.kwinrules`](kwin/maxidisc-mini.kwinrules).
3. Click **Apply**.

*(Optional)* Edit the imported rule and add **Virtual desktops → Force → All Desktops** (and **Skip taskbar** / **Skip switcher** if you prefer it out of `Alt+Tab`).

### Option B: Create the rule manually

1. Open **System Settings → Window Management → Window Rules → Add New…**.
2. Set the match criteria:
   - **Description:** `MaxiDisc Mini-Player`
   - **Window class (application):** *Substring Match* → `music-md-manager`
   - **Window types:** *Normal Window*
   - **Window title:** *Substring Match* → `MaxiDisc Mini` *(Substring Match handles Qt appending ` — MaxiDisc` on Wayland while never matching the main window)*
3. Click **Add Property…** and add:
   - **Keep above other windows:** *Force* → **Yes**
   - *(Optional)* **Virtual desktops:** *Force* → **All Desktops**
   - *(Optional)* **Skip taskbar:** *Force* → **Yes**
   - *(Optional)* **Skip switcher:** *Force* → **Yes**
4. Click **Apply**.

The rule takes effect immediately — toggle the mini-player (`m` or `Ctrl+M`) and it will stay floating above your other windows.
