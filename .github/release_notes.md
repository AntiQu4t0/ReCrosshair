# ReCrosshair 1.2.1

Download **ReCrosshair.exe** and run it. It is a single file: it contains Qt, the MSVC runtime
and the overlay DLL. No DLLs next to it, no installation.

Direct download:
[ReCrosshair.exe](https://github.com/AntiQu4t0/ReCrosshair/releases/latest/download/ReCrosshair.exe)

## What's fixed

- **Automatic update download**: the updater stopped every download after 8 MB with
  "Response too large". The single-file exe is about 18 MB, so automatic updates could
  not install it. The 8 MB limit now applies only to the GitHub API reply; the exe
  download allows up to 512 MB.
- **Install this version once by hand** if you have v1.1.1 or v1.2.0: their built-in
  updater still has the old limit. From v1.2.1 onward automatic updates work again.
  Settings and saved crosshairs stay.

Everything from 1.2.0 is included: new English dark interface, Library, drag & drop
images, accurate CS2/VALORANT conversion, static single-file exe.

## Usage

- Dark interface, tray, background close and crosshair toggle.
- External overlay recommended; injection is blocked if a known anti-cheat or a protected
  game is detected.
- Windows 10/11, 64 bit.
- Settings in `%APPDATA%\ReCrosshair`.

**Note:** the exe is not signed; Windows SmartScreen may ask for confirmation. No overlay can
guarantee the absence of anti-cheat false positives: use ReCrosshair only where it is allowed,
preferring the external overlay on competitive games.
