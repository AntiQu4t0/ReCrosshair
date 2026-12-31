# ReCrosshair — crosshair overlay for Windows

ReCrosshair is a Windows desktop app that draws a custom crosshair over any game: it is a
lightweight alternative to Crosshair X, with no external services and no changes to game
files.

- Import **VALORANT crosshair codes** (`0;P;c;5;...`).
- Import **CS2/CS:GO codes**: both the new 2026 format (`CS...`, 44 characters) and the
  classic `CSGO-XXXXX-XXXXX-XXXXX-XXXXX-XXXXX` (versions 1, 3 and 4).
- Use a **photo/image** (PNG, JPG, BMP, GIF, TIFF) as the crosshair, also with **drag & drop**.
- Editor with preview: length, thickness, gap, centre dot, outline, colour, opacity, offset,
  scale, T style, outer lines, shape (cross, circle, square, dot, quad).
- Two overlay modes:
  - a transparent, click-through **external window** that does not touch the game process;
  - an **injected DLL** with a DXGI/D3D11 hook, for true **exclusive fullscreen**.
- **Library** of crosshairs: save your crosshairs with a name and load, rename or delete them.
- **Qt** user interface in English, dark with white details, with a **sidebar** and four pages
  (Crosshair, Library, Overlay, Import from), **SVG** icons, animations, monitor selection and
  process list.
- **Where to import from** page with the ProSettings crosshair databases for CS2 and VALORANT
  and the steps to copy the code from the game.
- **Automatic updates**: the app checks GitHub releases at startup. If a new version exists it
  asks to install it and, if you agree, it updates and restarts by itself.
- Closing hides the app in the tray: the icon menu lets you turn the crosshair on or off and
  quit. Settings are saved in `%APPDATA%\ReCrosshair`.

> **Honest note about "works in every game".** The external overlay covers windowed,
> borderless and most "fullscreen" games on Windows 10/11 (which use Fullscreen
> Optimizations). True exclusive fullscreen needs injection, which works with **D3D11** games.
> **D3D12/Vulkan**-only games and games with kernel anti-cheat may need the external overlay
> (or borderless). Details are in the [technical guide](docs/TECNICA.md).

---

## Installation

[**Download the latest release**](https://github.com/AntiQu4t0/ReCrosshair/releases/latest) —
direct file: [**ReCrosshair-win64.exe**](https://github.com/AntiQu4t0/ReCrosshair/releases/latest/download/ReCrosshair-win64.exe).

The download is a single file, `ReCrosshair-win64.exe`: put it wherever you want and run it. It
already contains Qt and the MSVC runtime, so no DLLs are needed next to it. The overlay DLL is
embedded in the exe and is extracted to `%LOCALAPPDATA%\ReCrosshair` when needed. Settings stay
in `%APPDATA%\ReCrosshair`.

Each release also has a small `ReCrosshair.exe` loader (under 8 MB). It is for automatic
updates from versions 1.1.x, whose updater refuses files over 8 MB: it downloads
`ReCrosshair-win64.exe` and installs it. If you run the loader by hand, it fetches the app and
starts it in the same way.

The exe is not signed: Windows SmartScreen may ask for confirmation.

There are no update buttons: the app checks by itself at startup. If it finds a new version it
shows a window and installs only if you answer **Yes**. Settings do not change.

## Requirements

- Windows 10 or 11, 64-bit.
- Visual Studio 2022 (or later) with the **"Desktop development with C++"** workload.
- CMake ≥ 3.25 (the one bundled with Visual Studio is fine).
- **Qt 6.8** for MSVC 2022 x64 (`msvc2022_64`). With `aqtinstall`:

  ```bat
  pip install aqtinstall
  python -m aqt install-qt windows desktop 6.8.3 win64_msvc2022_64 -O C:\Qt
  ```

  Alternatively, the Qt installer with the *MSVC 2022 64-bit* component works too.

  The interface also uses the **Qt Svg** module (`qtsvg`), included in the standard
  installation and built separately by the workflow for the static build.

## Building

From an "x64 Native Tools Command Prompt for VS" in the project folder:

```bat
cmake -S . -B build -G "Visual Studio 18 2026" -A x64 -DCMAKE_PREFIX_PATH=C:/Qt/6.8.3/msvc2022_64
cmake --build build --config Release --parallel
```

With Visual Studio 2022 the generator is `"Visual Studio 17 2022"`. If `cmake` is not in PATH,
you can use the one bundled with VS:

```bat
"%ProgramFiles%\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe" -S . -B build -G "Visual Studio 18 2026" -A x64
```

Output in `build\Release\`:

| File | Description |
| --- | --- |
| `ReCrosshair.exe` | the Qt app; it needs the Qt DLLs next to it to run (see below) |
| `ReCrosshairBootstrap.exe` | small loader published as `ReCrosshair.exe` for old updaters |
| `ReCrosshairHook.dll` | development DLL, embedded in the release exe |
| `recrosshair_tests.exe` | decoder, rasterizer and image tests |
| `recrosshair_hook_test.exe` | end-to-end test of the DXGI hook and renderer |
| `recrosshair_safety_test.exe` | anti-cheat and protected game blocking test |
| `recrosshair_updater_test.exe` | version comparison and update folder test |

The build automatically copies `ReCrosshairHook.dll` next to `ReCrosshair.exe`. The
development build uses shared Qt, so to try the exe you need the Qt DLLs: copy them with

```bat
windeployqt --release --no-translations --no-system-d3d-compiler --no-opengl-sw build\Release\ReCrosshair.exe
```

### Tests

```bat
ctest --test-dir build -C Release --output-on-failure
```

The tests do not need a game: `recrosshair_hook_test` creates a real D3D11 window, loads the
DLL, draws the crosshair and checks the pixels in the backbuffer. `recrosshair_safety_test`
checks the recognition of protected games (CS2, VALORANT, Fortnite, Apex, League of Legends)
and of similar names.

CI builds and tests everything: see [CI/CD](#cicd). The D3D11 hook test needs a GPU and runs
only locally; on GitHub Actions it is skipped.

## Quick start

1. Run `ReCrosshair.exe`.
2. In the **Crosshair** page choose the source at the top right: **Code** (paste a code and
   press **Import**; the format is detected automatically) or **Image** (drag a file into the
   dashed area, or anywhere in the window, or press **Browse...** to pick it).
3. Adjust look and position with the sliders. The preview shows the crosshair at the **real
   size** of the selected monitor (1:1); the 2× and 4× buttons only enlarge it to see it
   better.
4. Press **Save** at the top right to keep the crosshair in the **Library** with a name. From
   the **Library** you can load it, rename it or delete it.
5. Open **Import from** to see where you can get a crosshair: the CS2 and VALORANT databases
   on ProSettings, the code from the game and custom images.
6. Go to **Overlay**, choose **External** or **Injected**, select the monitor and press
   **Activate overlay**.
7. For exclusive fullscreen use **Injected**: select the game process and press
   **Inject into process**, or **Launch game and inject...**. In this mode **Activate overlay**
   stays disabled until the DLL is injected into the game: injection turns the overlay on by
   itself. Injection is refused if ReCrosshair detects a known anti-cheat or a protected game.
8. Close the window with the **X**: ReCrosshair stays in the tray and the overlay keeps
   working. From the icon menu you can turn it on or off at any time.

### Tray and background close

The **X** does not close the app: it saves the settings, hides the window and leaves the
process and the overlay running. The ReCrosshair icon in the tray (bottom right, maybe in the
hidden icons drawer) opens this menu:

- **Open ReCrosshair** — shows the window again;
- **Turn crosshair on / Turn crosshair off** — shows or hides the crosshair, with a check mark
  when it is on;
- **Quit** — really closes the app.

There are no global hotkeys: you turn the crosshair on from the tray menu or with the
**Activate overlay** button on the Overlay page. In **Injected** mode both stay disabled until
a DLL has been injected into a process. If Explorer restarts, the icon is recreated
automatically.

### Library, images and sources

- **Save** (top right in the Crosshair page) asks for a name and copies the current crosshair
  into the **Library**; if the name already exists it asks whether to replace it. Saved
  crosshairs are stored in `%APPDATA%\ReCrosshair\settings.ini`.
- In the **Library** page each card shows the preview, the name, the source and the shape, with
  the **Load**, **Rename** (pencil icon) and **Delete** (trash icon) buttons. The number next
  to Library in the sidebar shows how many crosshairs are saved.
- Imported images are copied to `%APPDATA%\ReCrosshair\images` with a unique name: the Library
  keeps working even if the original file is moved or deleted.
- The **Where to import from** page collects:
  - the ProSettings [CS2 Crosshair Database](https://prosettings.net/tools/cs2-crosshair-database/)
    (code to copy and paste);
  - the ProSettings [VALORANT Crosshair Database](https://prosettings.net/tools/valorant-crosshair-database/);
  - the steps to copy the code from the game (CS2: Settings > Game > Crosshair > Share or
    import; VALORANT: Settings > Crosshair > Copy code);
  - drag & drop of a custom image.

  ProSettings links open in the default browser.

### Example codes

```text
0;P;c;5;h;0;0t;1;0l;4;0o;2;0a;1;0f;0;1b;0
```

VALORANT: cyan colour, outlines off, inner lines 4×1 px, gap 2 px.

```text
CSvbPubOq37zTGqtsPTP5QTrp5CB4xFXiKRLfzJsm49ZRe
```

New CS2 code (`cs2-v1` format, 44 characters after `CS`): Static Cross, centre dot, red.

```text
CSGO-ABCDE-ABCDE-ABCDE-ABCDE-ABCDE
```

Legacy CS:GO/CS2 code. ReCrosshair still imports it; updated CS2 rejects old `CSGO-` codes,
but the geometry is still useful to recreate the crosshair.

### Images

The image is resized keeping the aspect ratio: the longest side is `240 px × scale` at 1080p,
then it scales with the screen height. You can drag a PNG with transparency, a JPG, a BMP or
a GIF/TIFF into the **Image** area (or anywhere in the window), or pick it with **Browse...**.
The file is copied to `%APPDATA%\ReCrosshair\images`; the preview shows the real result.

## Code formats

### VALORANT

The code is a sequence of `key;value` pairs separated by `;`, with the primary section
introduced by `P` (it may be omitted, as in `0` or `0;NAME;...` for the default crosshair).
ReCrosshair reads the `P` section and applies the game defaults when a key is missing; the
ADS (`A`) and sniper (`S`) sections are ignored.

| Key | Meaning | Values |
| --- | --- | --- |
| `c` | default colour | 0 white, 1 green, 2 yellow-green, 3 green-yellow, 4 yellow, 5 cyan, 6 pink, 7 red, 8 custom |
| `u` | custom colour `RRGGBBAA` | used with `c;8` |
| `h` | outlines on/off | 0/1 |
| `t` / `o` | outline thickness / opacity | 1–6 / 0–1 |
| `d` / `z` / `a` | dot on/off, thickness, opacity | 0/1, 1–6, 0–1 |
| `0b` / `0t` / `0l` / `0v` / `0o` / `0a` | inner lines: on/off, thickness, length, vertical length, gap, opacity | see game |
| `0g` | independent vertical length | 0/1 |
| `1b` / `1t` / `1l` / `1v` / `1o` / `1a` | outer lines, same fields | see game |
| `0m` / `0f` / `1m` / `1f` | movement/firing errors | 0/1 |

Defaults for missing keys: outline on, 1 px, opacity 0.5; dot off, 2 px, opacity 1; inner
lines on, thickness 2, length 6, gap 3, opacity 0.8; outer lines **on**, thickness 2, length 2,
gap 10, opacity 0.35. Vertical length follows the horizontal one unless `0g`/`1g` is 1, then
`0v`/`1v` is used. Firing/movement error multipliers only change the crosshair while shooting or
moving; the static overlay draws it at rest.

VALORANT measurements are in **absolute pixels**: a `0l;4` is 4 px wide at both 1080p and
1440p. ReCrosshair reproduces this behaviour (`resolutionMode = absolute`), so the imported
crosshair has the same pixel size as in the game.

### CS2 / CS:GO

All codes use a base-57 alphabet:

```text
ABCDEFGHJKLMNOPQRSTUVWXYZabcdefhijkmnopqrstuvwxyz23456789
```

Characters are written from the least significant digit to the most significant; the
resulting bytes are big-endian. Byte 0 is a checksum (`sum(byte 1..n) % 256`), byte 1 is the
version.

| Format | Prefix | Characters | Bytes | Version |
| --- | --- | --- | --- | --- |
| CS2 2026 (`cs2-v1`) | `CS` | 44 | 32 | 1 |
| CS2 legacy v4 | `CSGO-` | 25 useful | 18 | 4 (24/09/2026) |
| CS2 legacy v3 | `CSGO-` | 25 useful | 18 | 3 (23/09/2026) |
| CS:GO legacy v1 | `CSGO-` | 25 useful | 18 | 1 |

In the new format the main fields are: screen height (bytes 2–3), style/flags (byte 4), RGBA
(5–8), outline RGBA (9–12), thickness+outline (13), gap int16 (14–15), length (16), spread
(17), bitfield (18–21), scope dot scale (22). In the legacy formats the geometry is
`gap/length/thickness` with `screenHeight` to normalize; v1 uses the old units as fractions
of a 480 px high screen.

ReCrosshair normalizes everything to a 1080p reference and then scales with the height of the
target surface, like CS2 does with `cl_crosshair_screen_height`.

The CS2 importer supports all styles 0-9, including the four arcs of **Static Quad**
(`splitRatio`), the **half outline** (top/left only, mode 2) and the outline colour with alpha.
The CS2 outline is always 1 px on screen and does not scale with the resolution.

## Automatic updates

There is no button: the check starts by itself at startup. If there is nothing new, the app
shows nothing. If there is a newer version, a window shows the version and the release notes;
**Yes** downloads, installs and restarts, **No** postpones.

- The version is in one place only: `project(ReCrosshair VERSION x.y.z)` in `CMakeLists.txt`.
  CMake generates `version.h` and the exe `VERSIONINFO`, so the number is always the same in
  the interface, in the file properties and in the updater.
- The check reads the latest release from `api.github.com`. If the API is blocked or has
  reached the limit of 60 requests per hour, it uses the redirect of
  `github.com/AntiQu4t0/ReCrosshair/releases/latest`: no limit and no token.
- The download goes to `%LOCALAPPDATA%\ReCrosshair\updates`, is checked (`MZ` signature) and
  replaces the exe: the running file is renamed with `.old`, the new version takes its place
  and starts. At the next restart the `.old` file is deleted.
- The update downloads `ReCrosshair-win64.exe`. Releases also contain the small
  `ReCrosshair.exe` loader for versions up to 1.2.1: their updater refuses files over 8 MB,
  so it downloads the loader, which then downloads and installs the full app.
- The update replaces only the exe, which already contains Qt: there are no DLLs to update.
- If the exe folder is not writable (for example `Program Files`), automatic installation
  fails with a message: download the exe from the Releases page.
- The check can be turned off with the key `autoUpdate=0` in `settings.ini`. The request goes
  only to GitHub and contains no PC data.

## CI/CD

Workflows in `.github/workflows/`:

| File | When | What it does |
| --- | --- | --- |
| `ci.yml` | push to `main`/`master`, pull requests | installs shared Qt 6.8.3, builds Release and Debug with `/WX` (warnings = errors), runs `ctest` except the D3D11 test and checks that the exe version matches `CMakeLists.txt` |
| `release.yml` | tag `v*` | checks that the tag is `vMAJOR.MINOR.PATCH` and matches the CMake version, builds **static** Qt 6.8.3 (qtbase + qtsvg, with cache), builds the exe as a single file, tests it, computes `SHA256SUMS.txt` and publishes the app exe, the small loader and the checksum |
| `codeql.yml` | push, pull requests, every Monday | static C++ analysis with CodeQL (`security-and-quality`) |
| `dependabot.yml` | weekly | updates action versions |

To create a release: update the version in `CMakeLists.txt` and `.github/release_notes.md`,
then `git tag vX.Y.Z && git push origin vX.Y.Z`. If the tag does not match the project
version, the workflow stops before publishing. Users with an older version see the update
prompt at the next start.

## The two overlay modes

### 1. External window (recommended)

`WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW`,
drawn with `UpdateLayeredWindow` and positioned at the centre of the selected monitor.

- Works in windowed, borderless and fullscreen with the Windows 10/11 **Fullscreen
  optimizations** (the default setting for most games).
- **Does not intercept mouse and keyboard** and does not steal focus.
- Does not touch the game process: it is the mode to use with anti-cheat and protected games.
- If the game really switches to **exclusive fullscreen**, Windows stops composing the desktop
  and the external window is no longer visible: in that case mode 2 is needed.

### 2. Injected DLL (exclusive fullscreen)

The DLL is loaded into the game process (`CreateRemoteThread` + `LoadLibraryW`) and hooks
`IDXGISwapChain::Present`/`Present1`; before each Present it draws the crosshair in the game
backbuffer with D3D11.

- Works even when the game has exclusive control of the display, because the crosshair is part
  of the game frame.
- Supports **D3D11** games (the vast majority: CS2, VALORANT/UE4, Apex, Fortnite, etc. when they
  use D3D11).
- Does **not** draw in D3D12-only or Vulkan games: the D3D12 backbuffer cannot be used by a
  D3D11 device. For those games use the external overlay or borderless.
- Anti-cheat software (Vanguard, VAC, EAC, BattlEye) can block or detect it. ReCrosshair
  refuses injection if it detects a known anti-cheat or a protected game; this is not a
  guarantee. On competitive games use the external overlay.
- In the app, **Activate overlay** stays disabled in this mode until the DLL is injected:
  injection turns the overlay on by itself.
- If the game runs as administrator, run ReCrosshair as administrator.
- 64-bit processes only.

## Known limits

- The external overlay does not appear in true **exclusive fullscreen** (a Windows limit, not
  the program's); use injection or borderless.
- Injection does not support D3D12/Vulkan, nor 32-bit processes.
- The overlay is static: CS2 dynamic styles (Dynamic Cross/Circle/Quad and legacy dynamic
  styles) are drawn at rest, as in the game's settings preview, and VALORANT firing/movement
  error spread is not simulated. CS2 recoil/spread and scope-dot fields are not drawn.
- VALORANT codes do not contain the source resolution: ReCrosshair treats them as absolute
  pixels, which is the game's behaviour.
- CS2 legacy v1 codes use the old units (fractions of 480 px) and all its styles 0-5 are
  crosses; that old geometry is converted as accurately as its format allows.
- The position is the monitor centre + offset; there is still no drag-and-drop editor.
- Injection is blocked for known games/anti-cheat; the list is best-effort, not exhaustive,
  and does not guarantee that an external overlay will not be detected.
- The tray icon can end up in the hidden icons drawer: drag it onto the taskbar if you want it
  always visible.

## Anti-cheat and safety

ReCrosshair **does not read or write game memory**, does not modify game files, does not
automate input and does not send data over the network. The external overlay is a normal
topmost click-through window; the injected overlay is a DLL inside the process and can be
detected.

To reduce false positives:

- the external overlay is the default mode and injects nothing into the game;
- before an injection ReCrosshair checks known anti-cheat processes (Vanguard, EAC, BattlEye,
  FACEIT, ESEA, PunkBuster, GameGuard, XignCode, ...);
- it refuses injection into the most common protected games (Valorant, CS2/CS:GO, Fortnite,
  Apex, Rainbow Six, Destiny 2, Rust, PUBG, Call of Duty, Overwatch, League of Legends,
  Genshin, Tarkov, ...);
- it asks for explicit confirmation before every injection;
- it does not try to hide from or bypass anti-cheat software.

**No overlay can guarantee the absence of false positives**: anti-cheat software can detect an
external window too, and the lists are best-effort, not exhaustive. You are responsible for
your use and for following the rules of the game, the tournament and the anti-cheat. On
competitive games use the external overlay and check that overlays are allowed.

## Project structure

```text
CMakeLists.txt
src/common/       shared model, IPC, rasterizer, code decoders
src/app/          Qt UI (sidebar, pages, theme, SVG icons, library), preview,
                  external overlay, injection, settings, updater
src/overlay/      DLL: DXGI Present/Present1 hook + D3D11 renderer
src/tests/        unit tests and end-to-end hook test
assets/icons/     SVG icons embedded in the exe
cmake/            generated version files (version.h, version.rc) and DLL embedding
docs/TECNICA.md   detailed explanation of hook, fullscreen, D3D11, formats
.github/          CI, release, CodeQL, Dependabot
```

The [technical guide](docs/TECNICA.md) explains step by step how the hook, D3D11 state saving,
shared memory, the rasterizer and the code formats work.

## Test status

In the development environment (Windows 11, Visual Studio 2026, x64):

- `recrosshair_tests` → all tests passed: VALORANT decoder, CS2 2026 (official vector), legacy
  v1/v4, base57/checksum, BMP images via WIC, rasterizer and premultiplied alpha.
- `recrosshair_hook_test` → **PASS**: the DLL hooks the DXGI vtable, draws the crosshair in the
  backbuffer (centre pixel `FF00FFFF`) and the background stays intact.
- Qt UI tests → **PASS**: the window builds and draws without errors (screenshots of the
  Crosshair, Library, Overlay and Where to import from pages with `--screenshot`, also with
  saved presets and the image source). Dialogs, tray, drag & drop and animations must be tried
  by hand: they are not covered by an automatic test.
- Package test → **PASS**: the static exe (18 MB, no DLLs next to it) starts from an empty
  folder, draws the interface and does not import Qt DLLs.
- `recrosshair_safety_test` → **PASS**: recognises protected games and similar names; on this
  machine it detects `vgtray.exe` (Vanguard) and injection is blocked before confirmation.
- `recrosshair_updater_test` → **PASS**: version comparison (numeric, leading `v`, suffixes)
  and update folder path.
- DLL log during the hook test: no exceptions.

## Disclaimer

Independent project, not affiliated with Riot Games, Valve, Microsoft or Crosshair X. VALORANT
and Counter-Strike are trademarks of their respective owners. The software is provided as is,
without warranty; use it at your own risk.
