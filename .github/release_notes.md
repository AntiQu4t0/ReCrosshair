# ReCrosshair 1.2.0

Download **ReCrosshair.exe** and run it. It is a single file: it contains Qt, the MSVC runtime
and the overlay DLL. No DLLs next to it, no installation.

Direct download:
[ReCrosshair.exe](https://github.com/AntiQu4t0/ReCrosshair/releases/latest/download/ReCrosshair.exe)

## What's new

### New interface

- **English interface, dark with white details**: sidebar with four pages (Crosshair, Library,
  Overlay, Import from), SVG icons, animated tabs, sliders and switches.
- **Library**: save the current crosshair with a name, then load, rename or delete it. Saved
  crosshairs are stored in `settings.ini`; imported images are copied to
  `%APPDATA%\ReCrosshair\images`.
- **Drag & drop images**: drop a PNG, JPG, BMP, GIF or TIFF anywhere in the window, or pick it
  with **Browse...**.
- **Where to import from** page: ProSettings databases for CS2 and VALORANT, how to copy the
  code from the game, custom images.
- **Safer injected overlay**: in Injected mode the **Activate overlay** button stays disabled
  until the DLL is injected into a process; the sidebar button was removed.
- **Automatic updates**: no button. At startup the app looks for a new version on GitHub and,
  if there is one, asks whether to install it. **Yes** downloads the exe, replaces the file and
  restarts; settings stay. It also works when the GitHub API is rate-limited: in that case it
  uses the redirect of the Releases page.
- **Real-size preview**: the crosshair is drawn at the resolution of the selected monitor, so
  at 1:1 it matches the overlay. The 2× and 4× buttons only enlarge it to see it better.
- **Version from a single source**: `CMakeLists.txt` generates the exe version (file property
  `1.2.0`) and the one shown in the app.

### More accurate crosshair conversion

- **CS2 2026 (`cs2-v1`) and legacy v3/v4**: all styles 0-9 are supported, including the four
  arcs of **Static Quad** with their split ratio, the **half outline** (top/left only), the
  outline colour with alpha and the fixed **1 px outline** that does not scale with the
  resolution. The game clamps for style, thickness, gap and screen height are applied.
- **Dynamic styles at rest**: Dynamic Cross, Dynamic Circle and Dynamic Quad use the same rest
  shape as the game's settings preview (closed up, with room for the centre dot when it is on).
- **CS:GO legacy v1**: styles 0-5 are now converted as crosses, with the old negative gap kept,
  and the centre dot follows the line thickness.
- **VALORANT**: correct default values for missing keys (including outer lines that are on by
  default), independent vertical lengths (`0g/1g`, `0v/1v`), custom colours in `RRGGBBAA`, and
  codes without the `P` section (`0`, `0;NAME;...`). Firing and movement error keys are ignored
  by the static overlay.
- **Rasterizer**: translucent layers (fills and outlines, also with different opacities) are
  merged by colour before compositing, so overlapping shapes no longer darken each other.
- **Editor**: new **Quad** shape option; imported CS2 Static Quad crosshairs show their arcs in
  the preview and in the overlay.

## Usage

- Dark interface, tray, background close and crosshair toggle.
- External overlay recommended; injection is blocked if a known anti-cheat or a protected
  game is detected.
- Windows 10/11, 64 bit.
- Settings in `%APPDATA%\ReCrosshair`.

Updating from an older version: replace the old `ReCrosshair.exe` with this one, or wait for
the built-in update prompt. Settings and saved crosshairs stay.

**Note:** the exe is not signed; Windows SmartScreen may ask for confirmation. No overlay can
guarantee the absence of anti-cheat false positives: use ReCrosshair only where it is allowed,
preferring the external overlay on competitive games.
