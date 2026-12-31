# ReCrosshair 1.2.2

Download **ReCrosshair-win64.exe** and run it. It is a single file: it contains Qt, the MSVC
runtime and the overlay DLL. No DLLs next to it, no installation.

Direct download:
[ReCrosshair-win64.exe](https://github.com/AntiQu4t0/ReCrosshair/releases/latest/download/ReCrosshair-win64.exe)

## What's new

- **Automatic update from old versions (1.1.1 and older)**: their updater stops every
  download at 8 MB ("Response too large") and the app is about 18 MB. Each release now
  also contains a small `ReCrosshair.exe` loader (under 8 MB). The old updater downloads
  the loader; the loader downloads `ReCrosshair-win64.exe` and installs it. Old versions
  update by themselves again, with no manual download.
- **Automatic update from 1.2.1**: the updater now picks `ReCrosshair-win64.exe` directly
  and skips the loader.

Everything from 1.2.1 and 1.2.0 is included: fixed update download limit, new English dark
interface, Library, drag & drop images, accurate CS2/VALORANT conversion and the static
single-file exe.

## Files in this release

- `ReCrosshair-win64.exe`: the app. Download and run this one.
- `ReCrosshair.exe`: small loader for the automatic update of old versions.
- `SHA256SUMS.txt`: SHA-256 checksum of both files.

## Usage

- Dark interface, tray, background close and crosshair toggle.
- External overlay recommended; injection is blocked if a known anti-cheat or a protected
  game is detected.
- Windows 10/11, 64 bit.
- Settings in `%APPDATA%\ReCrosshair`.

**Note:** the exe is not signed; Windows SmartScreen may ask for confirmation. No overlay can
guarantee the absence of anti-cheat false positives: use ReCrosshair only where it is allowed,
preferring the external overlay on competitive games.
