#pragma once

#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#ifndef WINVER
#define WINVER 0x0A00
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>
#include <cstdint>
#include <string>

namespace mirino {

// Nome della memoria condivisa usata dall'app per parlare con la DLL iniettata.
inline constexpr wchar_t kSharedName[] = L"Local\\ReCrosshair_Shared_v1";
inline constexpr uint32_t kConfigMagic = 0x4F4E524Du;   // 'MRNO'
inline constexpr uint32_t kConfigVersion = 2u;

enum SourceMode : int32_t {
    kSourceCode = 0,
    kSourceImage = 1,
};

enum OverlayMode : int32_t {
    kOverlayExternal = 0,   // finestra layered sopra al gioco
    kOverlayInjected = 1,   // DLL dentro al processo, hook DXGI
};

enum CrosshairShape : int32_t {
    kShapeCross = 0,
    kShapeCircle = 1,
    kShapeSquare = 2,
    kShapeDot = 3,
    kShapeQuad = 4,   // CS2 Static Quad: four ring arcs around the diagonals
};

enum ResolutionMode : int32_t {
    kScaleWithHeight = 0,   // come CS2: le misure sono px a referenceHeight
    kAbsolutePixels = 1,    // come Valorant: px assoluti, non scalano col monitor
};

struct ArmSet {
    int32_t enabled = 1;
    float length = 8.0f;          // px @ referenceHeight
    float lengthVertical = 0.0f;  // 0 => usa length
    float thickness = 2.0f;
    float gap = 3.0f;
    float opacity = 1.0f;         // 0..1
};

struct CrosshairConfig {
    uint32_t magic = kConfigMagic;
    uint32_t version = kConfigVersion;
    int32_t source = kSourceCode;
    int32_t shape = kShapeCross;
    uint32_t color = 0xFF00FFFFu;        // 0xAARRGGBB
    uint32_t outlineColor = 0xFF000000u; // 0xAARRGGBB
    float scale = 1.0f;
    float referenceHeight = 1080.0f;
    int32_t resolutionMode = kScaleWithHeight;
    int32_t tStyle = 0;
    int32_t outline = 1;
    float outlineSize = 1.0f;
    int32_t outlineHalf = 0;    // 1 => outline only above and to the left (CS2 half outline)
    int32_t outlineFixed = 0;   // 1 => outlineSize is in target pixels and does not scale
    float splitRatio = 1.0f;    // shape Quad: fraction of each 90 degree arc (0..1)
    int32_t dotEnabled = 0;
    float dotSize = 2.0f;
    float dotOpacity = 1.0f;
    ArmSet inner;
    ArmSet outer;
    float offsetX = 0.0f;
    float offsetY = 0.0f;
    wchar_t imagePath[520] = {};
    int32_t monitorIndex = 0;
    int32_t overlayMode = kOverlayExternal;
};

struct SharedState {
    volatile LONG revision;   // seqlock: dispari = scrittura in corso
    volatile LONG visible;
    CrosshairConfig config;
};

void DefaultConfig(CrosshairConfig* config);

std::wstring GetImagePath(const CrosshairConfig& config);
void SetImagePath(CrosshairConfig* config, const std::wstring& path);

// Scrittura/lettura senza lock tramite seqlock: la DLL legge a ogni Present.
void PublishConfig(SharedState* shared, const CrosshairConfig& config, bool visible);
bool ReadConfig(SharedState* shared, CrosshairConfig* config, bool* visible);

inline uint32_t MakeColor(uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255) {
    return (uint32_t(a) << 24) | (uint32_t(r) << 16) | (uint32_t(g) << 8) | uint32_t(b);
}
inline uint8_t ColorA(uint32_t c) { return uint8_t(c >> 24); }
inline uint8_t ColorR(uint32_t c) { return uint8_t(c >> 16); }
inline uint8_t ColorG(uint32_t c) { return uint8_t(c >> 8); }
inline uint8_t ColorB(uint32_t c) { return uint8_t(c); }

}  // namespace mirino
