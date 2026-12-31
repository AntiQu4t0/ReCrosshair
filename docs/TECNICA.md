# ReCrosshair — how it works

This guide explains the "how" and "why" behind ReCrosshair's technical choices: transparent
overlay, DXGI hook, D3D11 rendering, shared memory, rasterization and code decoding. It is
meant for anyone who wants to understand, modify or extend the program.

## 1. The problem: an overlay over a game

On Windows a normal application cannot simply "stay on top" of a fullscreen game. There are
three scenarios:

1. **Windowed / borderless fullscreen** — the game is a normal window without borders; DWM
   (Desktop Window Manager) composes all windows and a transparent `WS_EX_TOPMOST` window
   appears above the game. This is the simplest case.
2. **Fullscreen with "Fullscreen optimizations" (FSO)** — the game asks for exclusive
   fullscreen, but Windows 10/11 turns it into a flip model composed by DWM. A topmost window
   is still composed above it, even if it can break independent flip. This is the default
   behaviour for most modern games.
3. **True exclusive fullscreen (legacy)** — the game takes control of the display
   (`SetFullscreenState`, video mode change) and DWM no longer composes the desktop. No
   external window can appear. The only way is to draw **inside** the game frame, that is,
   hook its presentation API.

ReCrosshair implements both paths: the layered window for 1 and 2, the DLL with a DXGI hook
for 3 (and for those who prefer an overlay that is part of the frame).

## 2. External overlay: layered window

The window is created like this:

```text
WS_POPUP | WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST |
WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW
```

- `WS_EX_LAYERED` + `UpdateLayeredWindow` allow per-pixel drawing with premultiplied alpha.
- `WS_EX_TRANSPARENT` makes clicks transparent; `WM_NCHITTEST` returns `HTTRANSPARENT` and
  `WM_MOUSEACTIVATE` returns `MA_NOACTIVATE`.
- `WS_EX_NOACTIVATE` and `WS_EX_TOOLWINDOW` prevent the window from stealing focus or showing
  up in Alt+Tab.
- `WS_EX_TOPMOST` plus a timer every 2 seconds that brings the window back to the top
  (`SetWindowPos(HWND_TOPMOST, ...)`) to defend against games that bring themselves to the
  foreground on their own.

The content is a 32-bit BGRA **premultiplied** DIB, exactly as big as the crosshair and
centred on the selected monitor. `UpdateLayeredWindow` copies the DIB into the window layer
and updates position/size. There is no need to redraw the whole screen: the window is small
and changes only when the configuration changes.

The window is a borderless `WS_POPUP`: the client size matches the bitmap. The process is
**PerMonitorV2** and coordinates are in physical pixels, so the crosshair is 1:1 on screen
regardless of DPI.

Inherent limit: when a game enters exclusive fullscreen, DWM composition is bypassed and the
window disappears. There is no way around it from the outside.

### Tray and background close

The Qt interface keeps the same behaviour with `QSystemTrayIcon`: closing the window (`X`)
saves the settings, hides the window and lets the app and the overlay keep running. The tray
icon opens a menu with "Open ReCrosshair", "Turn crosshair on / Turn crosshair off" (checked
when on) and "Quit". The toggle calls the same `ToggleOverlay()` as the Overlay page button, so
it updates the shared memory and the overlay even when the window is hidden. A balloon message
explains, the first time only, that ReCrosshair stays in the background. No global hotkey is
registered. In **Injected** mode the toggle stays disabled until a DLL has been injected into
a process, because the overlay cannot appear without it.

## 3. DLL injection

For exclusive fullscreen ReCrosshair loads `ReCrosshairHook.dll` into the game process:

1. If the game has not started yet: `CreateProcessW` with `CREATE_SUSPENDED`, so the DLL enters
   before the game creates the graphics device.
2. `VirtualAllocEx` + `WriteProcessMemory` to write the DLL path into the remote process.
3. `CreateRemoteThread(LoadLibraryW, path)` and wait for the thread to finish.
4. `ResumeThread` to start the game.

For an already running game, the process is opened with `OpenProcess` and the same
`CreateRemoteThread` is executed. The rights `PROCESS_CREATE_THREAD | PROCESS_VM_OPERATION |
PROCESS_VM_WRITE | PROCESS_VM_READ` are needed: if the game is elevated, ReCrosshair must be
elevated too.

The DLL has the same bitness as the game: ReCrosshair is x64 and therefore supports only x64
games. The `IsWow64Process` check blocks 32-bit processes before trying injection.

`DllMain` does nothing heavy: it creates a thread that initializes logging, opens the shared
memory and installs the hook. This matters because `DllMain` runs under the loader lock and
calling D3D there is a bad idea.

## 4. DXGI Present hook

The DLL does not use an inline hook with a trampoline: it patches the **vtable** of the
process's `IDXGISwapChain` objects. It is a simpler technique and sufficient.

### Finding the vtable

The DLL creates two hidden "dummy" swapchains, one with `DXGI_SWAP_EFFECT_DISCARD` (bitblt
model) and one with `DXGI_SWAP_EFFECT_FLIP_DISCARD` (flip model), to intercept both possible
DXGI vtables. For each one:

```cpp
void** vtable = *reinterpret_cast<void***>(swapChain);
```

The indices used are those of `IDXGISwapChain`:

| Index | Method |
| --- | --- |
| 8 | `Present` |
| 22 | `Present1` (from `IDXGISwapChain1`) |

The vtable is an array of function pointers in `dxgi.dll`, shared by all swapchains of the
same class in the process. Patching the vtable **works even if the game has already created
its swapchain**, because the vtable pointer is the same. There is no need to inject before
the device is created (even if it is better anyway).

### Patch and call the original

`VirtualProtect` makes the vtable page writable, the original pointers are saved, the two
entries are replaced with `HookPresent`/`HookPresent1`, then the protection is restored. The
hook is per process, not global: it does not touch other games.

Every detour must call the original function. Since distinct vtables can exist, the DLL keeps
a small array (maximum 4) of `{vtable, originalPresent, originalPresent1}` and looks up the
original from the received object's `*reinterpret_cast<void***>(swapChain)`:

```cpp
HRESULT HookPresent(IDXGISwapChain* swap, UINT sync, UINT flags) {
    RenderSafely(swap);
    return FindPresent(swap)(swap, sync, flags);
}
```

Rendering is protected by `__try/__except`: a crash in drawing must not bring the game down.
The access violation is logged (up to 3 times) and the original is called.

Why not `MinHook`? An inline hook needs a trampoline and instruction copying; the vtable is
already an array of pointers, so the patch is a few lines with fewer moving parts. The
downside is that it works only for virtual calls (which is exactly how games call `Present`),
while an inline hook would also intercept direct calls.

### `Present1` and `ResizeBuffers`

`Present1` is patched because many engines (UE4 first of all) use it with presentation
descriptors. `ResizeBuffers` is **not** hooked: the renderer keeps no references to the
backbuffer between frames (it creates and releases the RTV every time), so the game can resize
the swapchain without getting `DXGI_ERROR_INVALID_CALL` for pending references.

## 5. D3D11 renderer

The renderer does not create its own device: it uses **the game device**, so it can write into
its backbuffer without sharing textures between devices.

### Getting device and context

From the backbuffer:

```cpp
ID3D11Texture2D* backbuffer;
swap->GetBuffer(0, IID_PPV_ARGS(&backbuffer));

IDXGISurface* surface;
backbuffer->QueryInterface(IID_PPV_ARGS(&surface));

ID3D11Device* device;
surface->GetDevice(IID_PPV_ARGS(&device));   // QI to ID3D11Device
device->GetImmediateContext(&context);
```

If `GetDevice(IID_ID3D11Device)` fails, the game uses another API (typically D3D12): the
renderer disables itself and logs the reason. It does not try to open the D3D12 backbuffer
with D3D11, because that is impossible: resources are bound to the device that created them.

### Pipeline

- Vertex shader with `SV_VertexID`: four vertices of a triangle strip, no vertex buffer.
  Coordinates are in pixels; the constant buffer contains centre, size, viewport size and
  padding.
- Pixel shader: samples the crosshair texture.
- Point sampler (the texture is already 1:1), clamp.
- Premultiplied blend: `SrcBlend = ONE`, `DestBlend = INV_SRC_ALPHA`, `SrcBlendAlpha = ONE`,
  `DestBlendAlpha = INV_SRC_ALPHA`.
- Rasterizer: cull none, scissor off, depth clip on.
- No depth buffer: `OMSetRenderTargets(1, &rtv, nullptr)` is set.

Shaders are compiled at runtime with `D3DCompile`, loading `d3dcompiler_47.dll` from
`System32` with its absolute path. The compiler DLL is **not unloaded**: `ID3DBlob` objects
have their vtable inside that DLL and an early `FreeLibrary` causes an access violation (bug
found and fixed during development, see the tests).

### State saving

Drawing on the game immediate context means sharing its state. Before drawing the state is
saved and after drawing it is restored:

- viewport (up to 16);
- render target and depth stencil;
- blend state, blend factor, sample mask;
- rasterizer state;
- input layout, primitive topology, vertex buffer, index buffer;
- vertex shader, pixel shader;
- shader resource and sampler of slot 0.

Without this saving the game could draw the next frame with the wrong pipeline. The
end-to-end test checks that the corner of the screen keeps its original clear colour while the
centre becomes cyan.

### Texture cache

The crosshair texture (BGRA premultiplied, `DXGI_FORMAT_B8G8R8A8_UNORM`) is recreated only
when the `revision` of the shared memory or the backbuffer height changes. Doing a WIC decode
and an upload every frame would be useless. The revision is incremented by the app on every
configuration change.

### D3D12/Vulkan limits

D3D12 would need a D3D12 pipeline on the game device, with its command queue and
synchronization; Vulkan would need a dedicated layer/overlay hook. These are possible
extensions, but not trivial and not needed for most competitive games (D3D11). The external
overlay covers these cases when the game is windowed, borderless or FSO.

## 6. App ↔ DLL communication

The app creates a named shared memory:

```text
Local\ReCrosshair_Shared_v1
```

It contains a `SharedState`:

```cpp
struct SharedState {
    volatile LONG revision;   // seqlock: odd = write in progress
    volatile LONG visible;
    CrosshairConfig config;   // POD, no pointers
};
```

Writing uses a seqlock: `revision` is incremented before and after copying the config, with
`MemoryBarrier()`. The reader (the DLL, at every Present) reads `revision`, copies the config,
reads `revision` again: if it changed or is odd, it retries. No lock, no wait in the game
rendering thread.

The DLL opens the mapping read-only (`FILE_MAP_READ`), so it cannot corrupt the app state.
`visible` is `true` only when the overlay is on **and** the mode is "injected" and the DLL has
been injected into the process: in external mode the DLL does not draw, to avoid two
overlapping crosshairs.

The configuration also contains the image path: the DLL loads it with WIC when the revision
changes. COM is initialized as MTA on the rendering thread the first time it is needed (WIC
does not require a particular apartment, but `CoCreateInstance` does).

## 7. Crosshair rasterization

The crosshair is drawn on the CPU into a BGRA **premultiplied** `Bitmap`, then loaded as a
texture or used for `UpdateLayeredWindow`.

Geometry model:

- `ArmSet` for inner and outer lines: `enabled`, `length`, `lengthVertical`, `thickness`,
  `gap`, `opacity`.
- Four arms (top, right, bottom, left), with T style removing the top arm.
- Square centre dot (CS2 and VALORANT use a square dot).
- Circle: ring with outer radius `gap + thickness`, width `max(thickness - 1, 1)`.
- Square: four bars around a square hole with side `2 × gap`.
- Quad (CS2 Static Quad): four arcs of a ring with inner radius `gap`, thickness `thickness`,
  each `splitRatio × 90°` wide and centred on a diagonal (`splitRatio` 0-1).
- Dot: square of side `dotSize`, drawn with `dotOpacity` (CS2 uses the line thickness).
- Outline: every shape is expanded by `outlineSize` and drawn **before** the fills. With
  `outlineHalf` it expands only above and to the left (rings/arcs grow by half on each side,
  shifted by -0.5); with `outlineFixed` the outline size is in target pixels and does not
  scale (CS2 uses 1 px on screen). The outline colour has its own alpha (VALORANT has a
  separate opacity).
- Opacity: every shape multiplies its own alpha by `opacity`; the base colour has its own
  alpha. Shapes with the same effective colour are merged into one layer (union), so
  overlapping bars/dot or overlapping outline pieces do not darken translucent colours.

Antialiasing: each layer is rendered into a 3× supersampled coverage mask (hard edges) and
composited once per output pixel with the averaged coverage. The result has soft edges
without special shaders or double-blended overlaps.

Scale:

```text
factor = scale × (targetHeight / referenceHeight)     // resolutionMode = scale
factor = scale                                        // resolutionMode = absolute
```

- CS2 uses `scale` (measurements are px at `screenHeight`).
- VALORANT uses `absolute` (measurements are absolute px).
- The CS2 outline uses `outlineFixed` with size 1, so it stays 1 px at any target height.
- The mode can be changed with the "Scale with resolution" checkbox.

Images are decoded with WIC into `GUID_WICPixelFormat32bppPBGRA` (premultiplied BGRA), resized
with a bilinear filter and composited with the same model. The longest side starts at 240 px
at 1080p, multiplied by `scale`.

The app preview is drawn at the selected monitor height, so at 1:1 it matches the overlay;
the 2× and 4× buttons only enlarge it on screen to show the details.

## 8. Code decoding

### VALORANT

The parser splits the string by `;`, finds the `P` section (primary) and reads the key/value
pairs up to `A`, `S` or `NAME`. If `P` is absent (`0`, `0;NAME;...` or advanced flags before
`P`) the game defaults are used, skipping the leading `s`/`p` option pairs. The game defaults
are applied to missing keys:

- outline on, thickness 1, opacity 0.5; dot off, thickness 2, opacity 1;
- inner lines on, thickness 2, length 6, gap 3, opacity 0.8;
- outer lines on, thickness 2, length 2, gap 10, opacity 0.35;
- vertical length equals horizontal unless `0g`/`1g` is 1, then `0v`/`1v` is used.
- firing/movement error keys (`0f`, `0e`, `0m`, `0s`, `1f`, ...) do not change the rest
  drawing and are ignored by the static overlay.

The palette is:

| `c` | Colour | Hex |
| --- | --- | --- |
| 0 | white | `#FFFFFF` |
| 1 | green | `#00FF00` |
| 2 | yellow-green | `#7FFF00` |
| 3 | green-yellow | `#DFFF00` |
| 4 | yellow | `#FFFF00` |
| 5 | cyan | `#00FFFF` |
| 6 | pink | `#FF00FF` |
| 7 | red | `#FF0000` |
| 8 | custom | `u;RRGGBBAA` |

`h/t/o` are outlines (on/off, thickness, opacity), `d/z/a` the dot, `0x`/`1x` the inner/outer
lines. Units are absolute pixels: the conversion in ReCrosshair is direct, with
`referenceHeight = 1080` and absolute mode.

### CS2 2026 and legacy

The container is a base-57 number with a 57-character alphabet. Characters are written from
the least significant digit to the most significant; to decode, the number is accumulated
starting from the last character and converted to big-endian bytes. Byte 0 is the checksum,
byte 1 the version.

**New `cs2-v1` format (32 bytes, prefix `CS`)**:

| Byte | Content |
| --- | --- |
| 0 | checksum (`sum(byte 1..31) % 256`) |
| 1 | version = 1 |
| 2–3 | `screen_height` (uint16 LE) |
| 4 | style (5 bits), recoil, dot, T |
| 5–8 | RGBA colour |
| 9–12 | outline RGBA colour |
| 13 | thickness (6 bits) + outline mode (2 bits) |
| 14–15 | gap int16 LE |
| 16 | length |
| 17 | dynamic spread limit |
| 18–21 | bitfield: split distance, alpha split, ratio, crosshair flags |
| 22 | `scope_dot_scale` |

The importer uses screen height, style/flags, colours, thickness, gap, length, outline mode
(0 none, 1 full, 2 half) and `splitRatio` from bytes 18-21 (bits 21-27). Recoil, spread,
dynamic split alphas and scope-dot fields do not affect the static rest drawing. CS2 clamps
style to 0-9, thickness to 32, gap to -3840..3840 and screen height to at least 240, like the
game does when reading a code.

**Legacy `legacy-v4` (18 bytes)**: style/flags in byte 2, RGBA in bytes 3–6, gap byte 7, length
byte 8, spread byte 9, bitfield 10–13 (split, alpha, ratio, thickness, outline mode),
`screen_height` in bytes 14–15. v3 is identical except the outline (on/off) and the absence of
the "half outline" and of the Static Square style. v1 (CS:GO) instead uses tenths as units
and a 480 px high reference screen for `size`, `thickness` and `gap`; ReCrosshair converts
them to 1080p with the factor `1080/480`.

Styles 0-9 are mapped like this (all evaluated at rest, as in the game's settings preview):

| Style | Shape and rest geometry |
| --- | --- |
| 0 Dynamic Cross | cross, gap 0 (or `thickness` when the dot is on) |
| 1 Dynamic Circle | ring, radius 0 (or `thickness` when the dot is on) |
| 2 Dynamic Cross (legacy) | cross, gap clamped to >= 0 |
| 3 Static Circle | ring, radius `max(1, gap)` |
| 4 Static Cross | cross, gap clamped to >= 0 |
| 5 Static Cross (shot feedback) | cross, gap clamped to >= 0 |
| 6 Dot Only | square dot of side `thickness` |
| 7 Dynamic Quad | cross at rest, gap clamped to >= 0 |
| 8 Static Square | square, hole `max(0, gap)` |
| 9 Static Quad | four arcs, inner radius `max(1, gap)`, span `splitRatio × 90°` |

All cross styles honour the T flag. The centre dot (flag or style 6) is a square of side
`thickness`. CS2 outline mode 1 is a full 1 px outline and mode 2 is the half outline
(top/left only); the outline colour is the RGBA from bytes 9-12 for `cs2-v1` and opaque black
for legacy codes. Legacy v3/v4 share the same style mapping, gap/length/thickness
normalization and split ratio; legacy v1 (CS:GO) has styles 0-5 which are all crosses (with
the old negative gap allowed to overlap).

All measurements are normalized to 1080p:

```text
value_1080 = value_px × 1080 / screenHeight
```

Then the renderer multiplies by `targetHeight / 1080`, reproducing CS2 scaling.
For v1: `value_1080 = tenths/10 × 1080/480`.

## 9. Why injection is "safe" but not invisible

The DLL:

- does not read or write game memory;
- does not modify files, capture input or automate anything;
- intercepts only `Present`/`Present1` and draws a quad with a texture;
- saves and restores the D3D11 state it touches.

Even so, it is a foreign DLL inside the process: anti-cheat software can see it, block it or
consider it tampering. Vanguard, VAC, EAC and BattlEye have different policies. This is why the
default mode is the external one and the injected mode is explicit, separate and documented.
Do not use ReCrosshair to get a competitive advantage: a custom crosshair is cosmetic, but
game/tournament rules may still forbid it.

ReCrosshair does not try to hide the DLL or the overlay. Before injecting it checks known
anti-cheat processes (Vanguard, EAC, BattlEye, FACEIT, ESEA, PunkBuster, GameGuard, XignCode,
...) and the names of the most common protected games; if it finds them, it refuses injection
and leaves the external overlay available. The list is best-effort and does not guarantee the
absence of false positives.

## 10. Debug and tests

- DLL log: `%TEMP%\ReCrosshairHook.log` (loading, hook, errors, exceptions).
- Unit tests: `build\Release\recrosshair_tests.exe` or `ctest`.
- End-to-end test: `recrosshair_hook_test.exe` creates a D3D11 swapchain, loads the DLL and
  checks the centre pixel. It is the test that found the compiler `FreeLibrary` bug.
- Anti-cheat test: `recrosshair_safety_test.exe` checks the recognition of protected games
  (CS2, VALORANT, Fortnite, Apex, League of Legends) and of similar names.
- External test: app start, close to tray, menu with on/off toggle, screen capture and cyan
  pixel count.

### Standalone exe and release

`cmake/embed_hook.cmake` generates an `RCDATA` resource with `ReCrosshairHook.dll`, so
`ReCrosshair.exe` is self-contained. At startup, if the DLL is not next to the exe, it is
extracted to `%LOCALAPPDATA%\ReCrosshair\ReCrosshairHook_<hash>.dll` and used for injection.
The name includes an FNV-1a hash of the content, so a new build does not overwrite a DLL that
a game still has loaded.

The `.github/workflows/release.yml` workflow builds on tag `v*` and publishes two exes in the
release: `ReCrosshair-win64.exe` is the app (about 18 MB), and `ReCrosshair.exe` is a small
loader (under 8 MB) taken from the `ReCrosshairBootstrap` target. The loader exists for the
updater of versions up to 1.2.1, which refuses downloads over 8 MB: it downloads
`ReCrosshair-win64.exe` and installs it. The updater from 1.2.2 picks `ReCrosshair-win64.exe`
directly. CI runs the unit and anti-cheat tests; the D3D11 hook test needs a GPU and must
be run locally.

If the injected overlay does not appear:

1. check that the game is D3D11 (not D3D12/Vulkan);
2. check that the process is x64;
3. run ReCrosshair as administrator if the game is elevated;
4. look at `%TEMP%\ReCrosshairHook.log`;
5. if the anti-cheat blocks `CreateRemoteThread`, use the external overlay.

## 11. Possible extensions

- Inline hook with MinHook to intercept direct `Present` calls too.
- D3D12 support (game command queue) and Vulkan (layer).
- Drag-and-drop crosshair editor with more profiles and configurable shortcuts.
- 32-bit process support by building an x86 DLL and an x86 launcher.
- Code signing and an installer to avoid antivirus false positives.
- WYSIWYG preview over the game background instead of the dark panel.

## References

- CS2 code layout: public `csgo-sharecode` (akiver) and `cs2-crosshair` (setposgg)
  specification, including the transition to the `cs2-v1` format of 30/09/2026.
- Microsoft documentation: `UpdateLayeredWindow`, `IDXGISwapChain::Present`,
  `ID3D11DeviceContext`, `IWICImagingFactory`.
- VALORANT: code format and palette reconstructed by the community.
