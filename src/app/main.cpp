#include "app/external_overlay.h"
#include "app/injector.h"
#include "common/codes.h"
#include "common/config.h"
#include "common/raster.h"
#include "resource.h"

#include <commctrl.h>
#include <commdlg.h>
#include <dwmapi.h>
#include <shlobj.h>
#include <shellapi.h>
#include <uxtheme.h>
#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <cwchar>
#include <string>
#include <vector>

namespace {

constexpr int kClientWidth = 1060;
constexpr int kClientHeight = 760;
constexpr int kPreviewTargetHeight = 2160;  // anteprima 2x rispetto al 1080p
constexpr UINT_PTR kTopmostTimer = 1;
constexpr UINT kTrayCallback = WM_APP + 1;
constexpr UINT kShowWindowMessage = WM_APP + 2;
constexpr UINT kTrayIconId = 1;
constexpr UINT kMenuShow = 9001;
constexpr UINT kMenuToggle = 9002;
constexpr UINT kMenuExit = 9003;
constexpr UINT kSliderGet = WM_USER + 10;
constexpr UINT kSliderSet = WM_USER + 11;

constexpr int IDC_TAB_CROSSHAIR = 100;
constexpr int IDC_TAB_OVERLAY = 101;
constexpr int IDC_RADIO_CODE = 110;
constexpr int IDC_RADIO_IMAGE = 111;
constexpr int IDC_EDIT_CODE = 112;
constexpr int IDC_BTN_IMPORT = 113;
constexpr int IDC_EDIT_IMAGE = 114;
constexpr int IDC_BTN_BROWSE = 115;
constexpr int IDC_STATIC_IMPORT = 116;

constexpr int IDC_SLIDER_BASE = 200;      // 200..208
constexpr int IDC_SLIDER_LABEL_BASE = 260;  // 260..268
constexpr int IDC_SLIDER_VALUE_BASE = 300;  // 300..308

constexpr int IDC_BTN_COLOR = 400;
constexpr int IDC_BTN_OUTLINE_COLOR = 401;
constexpr int IDC_CHK_TSTYLE = 402;
constexpr int IDC_CHK_OUTER = 403;
constexpr int IDC_CHK_RESSCALE = 404;
constexpr int IDC_COMBO_SHAPE = 405;
constexpr int IDC_BTN_RESET = 406;

constexpr int IDC_RADIO_EXTERNAL = 500;
constexpr int IDC_RADIO_INJECTED = 501;
constexpr int IDC_COMBO_MONITOR = 502;
constexpr int IDC_BTN_REFRESH_MONITORS = 503;
constexpr int IDC_COMBO_PROCESS = 504;
constexpr int IDC_BTN_REFRESH_PROCESSES = 505;
constexpr int IDC_BTN_INJECT = 506;
constexpr int IDC_BTN_LAUNCH = 507;
constexpr int IDC_BTN_TOGGLE = 508;

constexpr int IDC_STATIC_APPEARANCE = 700;
constexpr int IDC_STATIC_SHAPE = 701;
constexpr int IDC_STATIC_MONITOR = 702;
constexpr int IDC_STATIC_PROCESS = 703;
constexpr int IDC_STATIC_INFO = 704;
constexpr int IDC_STATIC_PREVIEW_HINT = 705;

constexpr int IDC_STATIC_STATUS = 800;

constexpr int kSliderCount = 9;
enum SliderIndex {
    SL_LENGTH = 0,
    SL_THICKNESS,
    SL_GAP,
    SL_DOT,
    SL_OUTLINE,
    SL_OPACITY,
    SL_OFFSET_X,
    SL_OFFSET_Y,
    SL_SCALE,
};

struct SliderSpec {
    const wchar_t* label;
    int minRaw;
    int maxRaw;
};

constexpr SliderSpec kSliders[kSliderCount] = {
    {L"Lunghezza", 0, 600},
    {L"Spessore", 5, 200},
    {L"Distanza", -100, 400},
    {L"Punto", 0, 200},
    {L"Contorno", 0, 60},
    {L"Opacità", 0, 100},
    {L"Offset X", -2000, 2000},
    {L"Offset Y", -2000, 2000},
    {L"Scala", 25, 300},
};

constexpr COLORREF kColorBackground = RGB(8, 11, 16);
constexpr COLORREF kColorPanel = RGB(15, 21, 29);
constexpr COLORREF kColorPanelRaised = RGB(21, 29, 39);
constexpr COLORREF kColorInput = RGB(9, 14, 20);
constexpr COLORREF kColorBorder = RGB(35, 47, 61);
constexpr COLORREF kColorText = RGB(232, 239, 247);
constexpr COLORREF kColorMuted = RGB(136, 151, 169);
constexpr COLORREF kColorAccent = RGB(92, 242, 200);
constexpr COLORREF kColorAccentInk = RGB(4, 19, 14);
constexpr COLORREF kColorSuccess = RGB(92, 242, 200);
constexpr COLORREF kColorError = RGB(255, 122, 133);
constexpr COLORREF kColorPreview = RGB(5, 8, 12);

struct MonitorInfo {
    RECT rect{};
    std::wstring device;
    bool primary = false;
};

struct ProcessInfo {
    DWORD pid = 0;
    std::wstring name;
    std::wstring title;
};

struct UiFonts {
    HFONT ui = nullptr;
    HFONT bold = nullptr;
    HFONT smallFont = nullptr;
    HFONT brand = nullptr;
};

HINSTANCE g_instance = nullptr;
HWND g_hwnd = nullptr;
int g_dpi = 96;
int g_tabIndex = 0;

mirino::CrosshairConfig g_config;
std::wstring g_codeText;
std::wstring g_imageCachePath;
FILETIME g_imageCacheTime{};
mirino::Bitmap g_imageCache;
mirino::Bitmap g_previewBitmap;
bool g_active = false;
bool g_exiting = false;
bool g_trayAdded = false;
bool g_closeHintShown = false;
UINT g_taskbarCreated = 0;
HICON g_appIcon = nullptr;
HCURSOR g_handCursor = nullptr;
NOTIFYICONDATAW g_trayIcon{};
std::wstring g_statusText;
COLORREF g_statusColor = kColorMuted;
COLORREF g_importColor = kColorMuted;

mirino::SharedState* g_shared = nullptr;
HANDLE g_sharedMapping = nullptr;
HANDLE g_instanceMutex = nullptr;
ExternalOverlay g_overlay;

std::vector<MonitorInfo> g_monitors;
std::vector<ProcessInfo> g_processes;
DWORD g_myPid = 0;

std::vector<HWND> g_tab0Controls;
std::vector<HWND> g_tab1Controls;
std::vector<HWND> g_codeControls;
std::vector<HWND> g_imageControls;

UiFonts g_fonts;
HBRUSH g_backgroundBrush = nullptr;
HBRUSH g_panelBrush = nullptr;
HBRUSH g_surfaceBrush = nullptr;
HBRUSH g_inputBrush = nullptr;
HBRUSH g_accentBrush = nullptr;
HBRUSH g_trackBrush = nullptr;
HBRUSH g_previewBrush = nullptr;
HPEN g_borderPen = nullptr;
HPEN g_accentPen = nullptr;
HPEN g_gridPen = nullptr;
HPEN g_centerPen = nullptr;

std::wstring g_settingsPath;

const wchar_t* const kOverlayInfoText =
    L"OVERLAY ESTERNO (consigliato)\n"
    L"Una finestra trasparente e click-through sta sopra al gioco.\n"
    L"Funziona in finestra, borderless e nel fullscreen con le\n"
    L"\"Ottimizzazioni schermo intero\" di Windows 10/11 (attive\n"
    L"per impostazione predefinita). Non inietta nulla nel gioco.\n"
    L"\n"
    L"OVERLAY INIETTATO (fullscreen esclusivo)\n"
    L"Una DLL disegna il mirino direttamente nel frame del gioco\n"
    L"tramite un hook di DXGI Present (D3D11). Serve solo per il\n"
    L"vero fullscreen esclusivo. Gli anti-cheat (Vanguard,\n"
    L"VAC, EAC, BattlEye) possono rilevarla: ReCrosshair\n"
    L"blocca l'iniezione se rileva un anti-cheat noto o un\n"
    L"gioco protetto. Non è una garanzia: sui giochi\n"
    L"competitivi usa l'overlay esterno.\n"
    L"\n"
    L"La DLL non legge né modifica la memoria del gioco: intercetta\n"
    L"Present e disegna un quad con la texture del mirino.\n"
    L"\n"
    L"Giochi D3D12/Vulkan: usa l'overlay esterno o il borderless.\n"
    L"\n"
    L"Per giochi avviati come admin, avvia ReCrosshair come admin.";

// ---------------------------------------------------------------------------
// Utility
// ---------------------------------------------------------------------------

int Scale(int value) {
    return MulDiv(value, g_dpi, 96);
}

UINT ScaleU(int value) {
    return UINT(MulDiv(value, g_dpi, 96));
}

std::string WideToUtf8(const std::wstring& text) {
    if (text.empty()) {
        return {};
    }
    const int size = WideCharToMultiByte(CP_UTF8, 0, text.c_str(), int(text.size()), nullptr, 0,
                                         nullptr, nullptr);
    std::string result(size_t(size), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.c_str(), int(text.size()), result.data(), size, nullptr,
                        nullptr);
    return result;
}

std::wstring FileNameOf(const std::wstring& path) {
    const size_t slash = path.find_last_of(L"\\/");
    return slash == std::wstring::npos ? path : path.substr(slash + 1);
}

std::wstring ExeDirectory() {
    wchar_t path[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, path, MAX_PATH);
    std::wstring result(path);
    const size_t slash = result.find_last_of(L"\\/");
    if (slash != std::wstring::npos) {
        result.resize(slash);
    }
    return result;
}

std::wstring ExtractEmbeddedHook() {
    HMODULE module = GetModuleHandleW(nullptr);
    HRSRC resource = FindResourceW(module, MAKEINTRESOURCEW(IDR_HOOK_DLL), RT_RCDATA);
    if (!resource) {
        return {};
    }
    HGLOBAL loaded = LoadResource(module, resource);
    if (!loaded) {
        return {};
    }
    const DWORD size = SizeofResource(module, resource);
    const void* data = LockResource(loaded);
    if (!data || size == 0) {
        return {};
    }

    uint64_t hash = 1469598103934665603ull;
    const auto* bytes = static_cast<const uint8_t*>(data);
    for (DWORD i = 0; i < size; ++i) {
        hash ^= bytes[i];
        hash *= 1099511628211ull;
    }

    PWSTR localAppData = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData, KF_FLAG_CREATE, nullptr, &localAppData))) {
        return {};
    }
    std::wstring directory(localAppData);
    CoTaskMemFree(localAppData);
    directory += L"\\ReCrosshair";
    CreateDirectoryW(directory.c_str(), nullptr);

    wchar_t fileName[64] = {};
    swprintf_s(fileName, L"ReCrosshairHook_%016llX.dll",
               static_cast<unsigned long long>(hash));
    const std::wstring path = directory + L"\\" + fileName;

    WIN32_FILE_ATTRIBUTE_DATA existing{};
    if (GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &existing) &&
        existing.nFileSizeHigh == 0 && existing.nFileSizeLow == size) {
        return path;
    }

    HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return {};
    }
    DWORD written = 0;
    const BOOL ok = WriteFile(file, data, size, &written, nullptr);
    CloseHandle(file);
    if (!ok || written != size) {
        DeleteFileW(path.c_str());
        return {};
    }
    return path;
}

std::wstring HookDllPath() {
    const std::wstring local = ExeDirectory() + L"\\ReCrosshairHook.dll";
    if (GetFileAttributesW(local.c_str()) != INVALID_FILE_ATTRIBUTES) {
        return local;
    }
    static const std::wstring extracted = ExtractEmbeddedHook();
    return extracted;
}

std::wstring ProcessImageName(HANDLE process) {
    wchar_t path[1024] = {};
    DWORD size = 1024;
    if (!QueryFullProcessImageNameW(process, 0, path, &size)) {
        return {};
    }
    return FileNameOf(path);
}

void SetControlFont(HWND control, HFONT font) {
    if (control && font) {
        SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
    }
}

HWND Control(const wchar_t* className, const wchar_t* text, DWORD style, int id,
             DWORD exStyle = 0) {
    return CreateWindowExW(exStyle, className, text, WS_CHILD | WS_VISIBLE | style, 0, 0, 10, 10,
                           g_hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), g_instance,
                           nullptr);
}

void Track(std::vector<HWND>& list, HWND control) {
    if (control) {
        list.push_back(control);
    }
}

// ---------------------------------------------------------------------------
// Impostazioni
// ---------------------------------------------------------------------------

void InitSettingsPath() {
    PWSTR roaming = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_RoamingAppData, KF_FLAG_CREATE, nullptr, &roaming))) {
        std::wstring directory(roaming);
        CoTaskMemFree(roaming);
        directory += L"\\ReCrosshair";
        CreateDirectoryW(directory.c_str(), nullptr);
        g_settingsPath = directory + L"\\settings.ini";
    } else {
        g_settingsPath = ExeDirectory() + L"\\recrosshair_settings.ini";
    }
}

int IniInt(const wchar_t* key, int fallback) {
    wchar_t buffer[64] = {};
    GetPrivateProfileStringW(L"recrosshair", key, L"", buffer, 64, g_settingsPath.c_str());
    return buffer[0] ? _wtoi(buffer) : fallback;
}

float IniFloat(const wchar_t* key, float fallback) {
    wchar_t buffer[64] = {};
    GetPrivateProfileStringW(L"recrosshair", key, L"", buffer, 64, g_settingsPath.c_str());
    return buffer[0] ? float(_wtof(buffer)) : fallback;
}

std::wstring IniString(const wchar_t* key, const wchar_t* fallback) {
    wchar_t buffer[1024] = {};
    GetPrivateProfileStringW(L"recrosshair", key, fallback, buffer, 1024, g_settingsPath.c_str());
    return buffer;
}

uint32_t IniColor(const wchar_t* key, uint32_t fallback) {
    wchar_t buffer[64] = {};
    GetPrivateProfileStringW(L"recrosshair", key, L"", buffer, 64, g_settingsPath.c_str());
    if (!buffer[0]) {
        return fallback;
    }
    return uint32_t(wcstoul(buffer, nullptr, 16));
}

void WriteIniInt(const wchar_t* key, int value) {
    wchar_t buffer[32] = {};
    swprintf_s(buffer, L"%d", value);
    WritePrivateProfileStringW(L"recrosshair", key, buffer, g_settingsPath.c_str());
}

void WriteIniFloat(const wchar_t* key, float value) {
    wchar_t buffer[64] = {};
    swprintf_s(buffer, L"%.3f", value);
    WritePrivateProfileStringW(L"recrosshair", key, buffer, g_settingsPath.c_str());
}

void WriteIniString(const wchar_t* key, const std::wstring& value) {
    WritePrivateProfileStringW(L"recrosshair", key, value.c_str(), g_settingsPath.c_str());
}

void WriteIniColor(const wchar_t* key, uint32_t value) {
    wchar_t buffer[32] = {};
    swprintf_s(buffer, L"%08X", value);
    WritePrivateProfileStringW(L"recrosshair", key, buffer, g_settingsPath.c_str());
}

void LoadSettings() {
    mirino::DefaultConfig(&g_config);

    g_config.source = IniInt(L"source", g_config.source);
    g_config.shape = IniInt(L"shape", g_config.shape);
    g_config.color = IniColor(L"color", g_config.color);
    g_config.outlineColor = IniColor(L"outlineColor", g_config.outlineColor);
    g_config.scale = IniFloat(L"scale", g_config.scale);
    g_config.referenceHeight = IniFloat(L"referenceHeight", g_config.referenceHeight);
    g_config.resolutionMode = IniInt(L"resolutionMode", g_config.resolutionMode);
    g_config.tStyle = IniInt(L"tStyle", g_config.tStyle);
    g_config.outline = IniInt(L"outline", g_config.outline);
    g_config.outlineSize = IniFloat(L"outlineSize", g_config.outlineSize);
    g_config.dotEnabled = IniInt(L"dotEnabled", g_config.dotEnabled);
    g_config.dotSize = IniFloat(L"dotSize", g_config.dotSize);
    g_config.dotOpacity = IniFloat(L"dotOpacity", g_config.dotOpacity);
    g_config.inner.enabled = IniInt(L"innerEnabled", g_config.inner.enabled);
    g_config.inner.length = IniFloat(L"innerLength", g_config.inner.length);
    g_config.inner.lengthVertical = IniFloat(L"innerLengthV", g_config.inner.lengthVertical);
    g_config.inner.thickness = IniFloat(L"innerThickness", g_config.inner.thickness);
    g_config.inner.gap = IniFloat(L"innerGap", g_config.inner.gap);
    g_config.inner.opacity = IniFloat(L"innerOpacity", g_config.inner.opacity);
    g_config.outer.enabled = IniInt(L"outerEnabled", g_config.outer.enabled);
    g_config.outer.length = IniFloat(L"outerLength", g_config.outer.length);
    g_config.outer.lengthVertical = IniFloat(L"outerLengthV", g_config.outer.lengthVertical);
    g_config.outer.thickness = IniFloat(L"outerThickness", g_config.outer.thickness);
    g_config.outer.gap = IniFloat(L"outerGap", g_config.outer.gap);
    g_config.outer.opacity = IniFloat(L"outerOpacity", g_config.outer.opacity);
    g_config.offsetX = IniFloat(L"offsetX", g_config.offsetX);
    g_config.offsetY = IniFloat(L"offsetY", g_config.offsetY);
    g_config.monitorIndex = IniInt(L"monitor", g_config.monitorIndex);
    g_config.overlayMode = IniInt(L"overlayMode", g_config.overlayMode);
    g_config.magic = mirino::kConfigMagic;
    g_config.version = mirino::kConfigVersion;
    mirino::SetImagePath(&g_config, IniString(L"image", L""));
    g_codeText = IniString(L"code", L"");

    g_config.source = std::clamp(g_config.source, 0, 1);
    g_config.shape = std::clamp(g_config.shape, 0, 3);
    g_config.resolutionMode = std::clamp(g_config.resolutionMode, 0, 1);
    g_config.overlayMode = std::clamp(g_config.overlayMode, 0, 1);
    g_config.monitorIndex = std::max(g_config.monitorIndex, 0);
    g_config.scale = std::clamp(g_config.scale, 0.25f, 3.0f);
    g_config.referenceHeight = std::clamp(g_config.referenceHeight, 240.0f, 4320.0f);
}

void SaveSettings() {
    if (g_settingsPath.empty()) {
        return;
    }
    WriteIniInt(L"source", g_config.source);
    WriteIniInt(L"shape", g_config.shape);
    WriteIniColor(L"color", g_config.color);
    WriteIniColor(L"outlineColor", g_config.outlineColor);
    WriteIniFloat(L"scale", g_config.scale);
    WriteIniFloat(L"referenceHeight", g_config.referenceHeight);
    WriteIniInt(L"resolutionMode", g_config.resolutionMode);
    WriteIniInt(L"tStyle", g_config.tStyle);
    WriteIniInt(L"outline", g_config.outline);
    WriteIniFloat(L"outlineSize", g_config.outlineSize);
    WriteIniInt(L"dotEnabled", g_config.dotEnabled);
    WriteIniFloat(L"dotSize", g_config.dotSize);
    WriteIniFloat(L"dotOpacity", g_config.dotOpacity);
    WriteIniInt(L"innerEnabled", g_config.inner.enabled);
    WriteIniFloat(L"innerLength", g_config.inner.length);
    WriteIniFloat(L"innerLengthV", g_config.inner.lengthVertical);
    WriteIniFloat(L"innerThickness", g_config.inner.thickness);
    WriteIniFloat(L"innerGap", g_config.inner.gap);
    WriteIniFloat(L"innerOpacity", g_config.inner.opacity);
    WriteIniInt(L"outerEnabled", g_config.outer.enabled);
    WriteIniFloat(L"outerLength", g_config.outer.length);
    WriteIniFloat(L"outerLengthV", g_config.outer.lengthVertical);
    WriteIniFloat(L"outerThickness", g_config.outer.thickness);
    WriteIniFloat(L"outerGap", g_config.outer.gap);
    WriteIniFloat(L"outerOpacity", g_config.outer.opacity);
    WriteIniFloat(L"offsetX", g_config.offsetX);
    WriteIniFloat(L"offsetY", g_config.offsetY);
    WriteIniInt(L"monitor", g_config.monitorIndex);
    WriteIniInt(L"overlayMode", g_config.overlayMode);
    WriteIniString(L"image", mirino::GetImagePath(g_config));
    WriteIniString(L"code", g_codeText);
}

// ---------------------------------------------------------------------------
// Stato condiviso con la DLL
// ---------------------------------------------------------------------------

void CreateSharedState() {
    g_sharedMapping = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0,
                                         sizeof(mirino::SharedState), mirino::kSharedName);
    if (!g_sharedMapping) {
        return;
    }
    void* view = MapViewOfFile(g_sharedMapping, FILE_MAP_ALL_ACCESS, 0, 0,
                               sizeof(mirino::SharedState));
    if (!view) {
        CloseHandle(g_sharedMapping);
        g_sharedMapping = nullptr;
        return;
    }
    g_shared = static_cast<mirino::SharedState*>(view);
    ZeroMemory(g_shared, sizeof(mirino::SharedState));
    mirino::PublishConfig(g_shared, g_config, false);
}

void PublishShared() {
    if (g_shared) {
        const bool injected = g_active && g_config.overlayMode == mirino::kOverlayInjected;
        mirino::PublishConfig(g_shared, g_config, injected);
    }
}

void LayoutAll();
void UpdateTrayTip();
void ThemeNativeControl(HWND control, const wchar_t* theme);

// ---------------------------------------------------------------------------
// Font e colori
// ---------------------------------------------------------------------------

void CreateFonts() {
    const int baseHeight = -MulDiv(9, g_dpi, 72);
    g_fonts.ui = CreateFontW(baseHeight, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                             OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                             DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    g_fonts.bold = CreateFontW(baseHeight, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                               DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                               CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    g_fonts.smallFont = CreateFontW(-MulDiv(8, g_dpi, 72), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    g_fonts.brand = CreateFontW(-MulDiv(19, g_dpi, 72), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                                DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
}

void ApplyFonts() {
    EnumChildWindows(
        g_hwnd,
        [](HWND child, LPARAM) -> BOOL {
            SendMessageW(child, WM_SETFONT, reinterpret_cast<WPARAM>(g_fonts.ui), TRUE);
            return TRUE;
        },
        0);
    SetControlFont(GetDlgItem(g_hwnd, IDC_STATIC_APPEARANCE), g_fonts.bold);
    SetControlFont(GetDlgItem(g_hwnd, IDC_STATIC_SHAPE), g_fonts.bold);
    SetControlFont(GetDlgItem(g_hwnd, IDC_STATIC_MONITOR), g_fonts.bold);
    SetControlFont(GetDlgItem(g_hwnd, IDC_STATIC_PROCESS), g_fonts.bold);
    SetControlFont(GetDlgItem(g_hwnd, IDC_STATIC_INFO), g_fonts.smallFont);
    SetControlFont(GetDlgItem(g_hwnd, IDC_STATIC_STATUS), g_fonts.smallFont);
    SetControlFont(GetDlgItem(g_hwnd, IDC_STATIC_PREVIEW_HINT), g_fonts.smallFont);
    SetControlFont(GetDlgItem(g_hwnd, IDC_STATIC_IMPORT), g_fonts.ui);
    SetControlFont(GetDlgItem(g_hwnd, IDC_BTN_TOGGLE), g_fonts.bold);
    SetControlFont(GetDlgItem(g_hwnd, IDC_BTN_IMPORT), g_fonts.bold);
}

void RecreateFonts() {
    const UiFonts old = g_fonts;
    CreateFonts();
    ApplyFonts();
    if (old.ui) DeleteObject(old.ui);
    if (old.bold) DeleteObject(old.bold);
    if (old.smallFont) DeleteObject(old.smallFont);
    if (old.brand) DeleteObject(old.brand);
}

void CreateBrushes() {
    g_backgroundBrush = CreateSolidBrush(kColorBackground);
    g_panelBrush = CreateSolidBrush(kColorPanel);
    g_surfaceBrush = CreateSolidBrush(kColorPanelRaised);
    g_inputBrush = CreateSolidBrush(kColorInput);
    g_accentBrush = CreateSolidBrush(kColorAccent);
    g_trackBrush = CreateSolidBrush(RGB(35, 47, 61));
    g_previewBrush = CreateSolidBrush(kColorPreview);
    g_borderPen = CreatePen(PS_SOLID, 1, kColorBorder);
    g_accentPen = CreatePen(PS_SOLID, 1, kColorAccent);
    g_gridPen = CreatePen(PS_SOLID, 1, RGB(22, 31, 42));
    g_centerPen = CreatePen(PS_SOLID, 1, RGB(43, 57, 74));
    g_handCursor = LoadCursorW(nullptr, IDC_HAND);
}

// ---------------------------------------------------------------------------
// Monitor e processi
// ---------------------------------------------------------------------------

BOOL CALLBACK MonitorProc(HMONITOR monitor, HDC, LPRECT, LPARAM) {
    MONITORINFOEXW info{};
    info.cbSize = sizeof(info);
    if (GetMonitorInfoW(monitor, &info)) {
        MonitorInfo entry;
        entry.rect = info.rcMonitor;
        entry.device = info.szDevice;
        entry.primary = (info.dwFlags & MONITORINFOF_PRIMARY) != 0;
        g_monitors.push_back(entry);
    }
    return TRUE;
}

void RefreshMonitors() {
    g_monitors.clear();
    EnumDisplayMonitors(nullptr, nullptr, MonitorProc, 0);
    HWND combo = GetDlgItem(g_hwnd, IDC_COMBO_MONITOR);
    if (!combo) {
        return;
    }
    SendMessageW(combo, CB_RESETCONTENT, 0, 0);
    for (size_t i = 0; i < g_monitors.size(); ++i) {
        const MonitorInfo& monitor = g_monitors[i];
        wchar_t text[128] = {};
        swprintf_s(text, L"%zu: %ldx%ld%s", i + 1, monitor.rect.right - monitor.rect.left,
                   monitor.rect.bottom - monitor.rect.top, monitor.primary ? L" (primario)" : L"");
        SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(text));
    }
    if (g_monitors.empty()) {
        g_config.monitorIndex = 0;
    } else {
        g_config.monitorIndex = std::clamp(g_config.monitorIndex, 0, int(g_monitors.size()) - 1);
    }
    SendMessageW(combo, CB_SETCURSEL, g_config.monitorIndex, 0);
}

const MonitorInfo* CurrentMonitor() {
    if (g_monitors.empty()) {
        return nullptr;
    }
    const int index = std::clamp(g_config.monitorIndex, 0, int(g_monitors.size()) - 1);
    return &g_monitors[size_t(index)];
}

BOOL CALLBACK ProcessProc(HWND window, LPARAM lp) {
    auto& pids = *reinterpret_cast<std::vector<DWORD>*>(lp);
    if (!IsWindowVisible(window)) {
        return TRUE;
    }
    const LONG_PTR exStyle = GetWindowLongPtrW(window, GWL_EXSTYLE);
    if (exStyle & WS_EX_TOOLWINDOW) {
        return TRUE;
    }
    if (GetWindowTextLengthW(window) == 0) {
        return TRUE;
    }
    DWORD cloaked = 0;
    if (SUCCEEDED(DwmGetWindowAttribute(window, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) && cloaked) {
        return TRUE;
    }
    DWORD pid = 0;
    GetWindowThreadProcessId(window, &pid);
    if (pid == 0 || pid == g_myPid) {
        return TRUE;
    }
    if (std::find(pids.begin(), pids.end(), pid) != pids.end()) {
        return TRUE;
    }

    wchar_t title[512] = {};
    GetWindowTextW(window, title, 512);
    std::wstring titleText(title);
    if (titleText.size() > 68) {
        titleText = titleText.substr(0, 65) + L"...";
    }

    std::wstring name = L"?";
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (process) {
        wchar_t imagePath[1024] = {};
        DWORD size = 1024;
        if (QueryFullProcessImageNameW(process, 0, imagePath, &size)) {
            name = FileNameOf(imagePath);
        }
        CloseHandle(process);
    }

    pids.push_back(pid);
    g_processes.push_back(ProcessInfo{pid, name, titleText});
    return TRUE;
}

void RefreshProcesses() {
    HWND combo = GetDlgItem(g_hwnd, IDC_COMBO_PROCESS);
    if (!combo) {
        return;
    }
    g_processes.clear();
    std::vector<DWORD> seen;
    EnumWindows(ProcessProc, reinterpret_cast<LPARAM>(&seen));
    std::sort(g_processes.begin(), g_processes.end(), [](const ProcessInfo& a, const ProcessInfo& b) {
        return wcscmp(a.name.c_str(), b.name.c_str()) < 0;
    });

    SendMessageW(combo, CB_RESETCONTENT, 0, 0);
    for (const ProcessInfo& process : g_processes) {
        wchar_t text[720] = {};
        swprintf_s(text, L"%s — %s (PID %lu)", process.name.c_str(), process.title.c_str(),
                   static_cast<unsigned long>(process.pid));
        const LRESULT index = SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(text));
        if (index >= 0) {
            SendMessageW(combo, CB_SETITEMDATA, WPARAM(index), LPARAM(process.pid));
        }
    }
    if (!g_processes.empty()) {
        SendMessageW(combo, CB_SETCURSEL, 0, 0);
    }
}

// ---------------------------------------------------------------------------
// Stato / messaggi
// ---------------------------------------------------------------------------

void SetStatus(const std::wstring& text, COLORREF color) {
    g_statusText = text;
    g_statusColor = color;
    if (HWND status = GetDlgItem(g_hwnd, IDC_STATIC_STATUS)) {
        SetWindowTextW(status, text.c_str());
        InvalidateRect(status, nullptr, TRUE);
    }
}

void SetImportStatus(const std::wstring& text, COLORREF color) {
    g_importColor = color;
    if (HWND status = GetDlgItem(g_hwnd, IDC_STATIC_IMPORT)) {
        SetWindowTextW(status, text.c_str());
        InvalidateRect(status, nullptr, TRUE);
    }
}

// ---------------------------------------------------------------------------
// Crosshair: slider e aggiornamenti
// ---------------------------------------------------------------------------

int SliderRawFromConfig(int index) {
    float value = 0.0f;
    switch (index) {
        case SL_LENGTH: value = g_config.inner.length * 10.0f; break;
        case SL_THICKNESS: value = g_config.inner.thickness * 10.0f; break;
        case SL_GAP: value = g_config.inner.gap * 10.0f; break;
        case SL_DOT: value = g_config.dotSize * 10.0f; break;
        case SL_OUTLINE: value = g_config.outlineSize * 10.0f; break;
        case SL_OPACITY: value = g_config.inner.opacity * 100.0f; break;
        case SL_OFFSET_X: value = g_config.offsetX * 10.0f; break;
        case SL_OFFSET_Y: value = g_config.offsetY * 10.0f; break;
        case SL_SCALE: value = g_config.scale * 100.0f; break;
        default: break;
    }
    return std::clamp(int(std::lround(value)), kSliders[index].minRaw, kSliders[index].maxRaw);
}

void ApplySliderToConfig(int index, int raw) {
    const float units = float(raw);
    switch (index) {
        case SL_LENGTH:
            g_config.inner.length = units / 10.0f;
            break;
        case SL_THICKNESS:
            g_config.inner.thickness = units / 10.0f;
            break;
        case SL_GAP:
            g_config.inner.gap = units / 10.0f;
            break;
        case SL_DOT:
            g_config.dotSize = units / 10.0f;
            g_config.dotEnabled = raw > 0 ? 1 : 0;
            break;
        case SL_OUTLINE:
            g_config.outlineSize = units / 10.0f;
            g_config.outline = raw > 0 ? 1 : 0;
            break;
        case SL_OPACITY:
            g_config.inner.opacity = units / 100.0f;
            break;
        case SL_OFFSET_X:
            g_config.offsetX = units / 10.0f;
            break;
        case SL_OFFSET_Y:
            g_config.offsetY = units / 10.0f;
            break;
        case SL_SCALE:
            g_config.scale = units / 100.0f;
            break;
        default:
            break;
    }
}

std::wstring FormatSlider(int index, int raw) {
    wchar_t buffer[64] = {};
    if (index == SL_OPACITY || index == SL_SCALE) {
        swprintf_s(buffer, L"%d%%", raw);
    } else if (index == SL_GAP || index == SL_OFFSET_X || index == SL_OFFSET_Y) {
        swprintf_s(buffer, L"%+.1f px", raw / 10.0);
    } else {
        swprintf_s(buffer, L"%.1f px", raw / 10.0);
    }
    return buffer;
}

void EnsureImageLoaded() {
    const std::wstring path = mirino::GetImagePath(g_config);
    FILETIME writeTime{};
    bool fileExists = false;
    WIN32_FILE_ATTRIBUTE_DATA data{};
    if (!path.empty() && GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &data)) {
        writeTime = data.ftLastWriteTime;
        fileExists = true;
    }
    const bool changed = path != g_imageCachePath ||
                         CompareFileTime(&writeTime, &g_imageCacheTime) != 0;
    if (changed) {
        g_imageCache = fileExists ? mirino::LoadImageFile(path) : mirino::Bitmap{};
        g_imageCachePath = path;
        g_imageCacheTime = writeTime;
    }
}

void RefreshPreview() {
    if (g_config.source == mirino::kSourceImage) {
        EnsureImageLoaded();
        g_previewBitmap = mirino::RenderImageOverlay(g_imageCache, g_config, kPreviewTargetHeight);
    } else {
        g_previewBitmap = mirino::RenderOverlay(g_config, kPreviewTargetHeight);
    }
    RECT preview{Scale(20), Scale(76), Scale(600), Scale(696)};
    InvalidateRect(g_hwnd, &preview, FALSE);
}

void UpdateOverlay() {
    const bool injected = g_config.overlayMode == mirino::kOverlayInjected;
    PublishShared();
    if (!g_active || injected) {
        g_overlay.Hide();
        return;
    }
    const MonitorInfo* monitor = CurrentMonitor();
    if (!monitor) {
        g_overlay.Hide();
        return;
    }

    mirino::Bitmap bitmap;
    if (g_config.source == mirino::kSourceImage) {
        EnsureImageLoaded();
        bitmap = mirino::RenderImageOverlay(g_imageCache, g_config, monitor->rect.bottom - monitor->rect.top);
    } else {
        bitmap = mirino::RenderOverlay(g_config, monitor->rect.bottom - monitor->rect.top);
    }
    if (bitmap.Empty()) {
        g_overlay.Hide();
        return;
    }

    const int height = monitor->rect.bottom - monitor->rect.top;
    const int width = monitor->rect.right - monitor->rect.left;
    const float factor = float(height) / 1080.0f;
    const int centerX = monitor->rect.left + width / 2 + int(std::lround(g_config.offsetX * factor));
    const int centerY = monitor->rect.top + height / 2 + int(std::lround(g_config.offsetY * factor));
    g_overlay.Update(g_hwnd, bitmap, centerX - bitmap.width / 2, centerY - bitmap.height / 2);
}

void UpdateToggleButton() {
    SetWindowTextW(GetDlgItem(g_hwnd, IDC_BTN_TOGGLE),
                   g_active ? L"Disattiva overlay" : L"Attiva overlay");
    InvalidateRect(GetDlgItem(g_hwnd, IDC_BTN_TOGGLE), nullptr, TRUE);
}

void ToggleOverlay() {
    g_active = !g_active;
    UpdateToggleButton();
    UpdateTrayTip();
    UpdateOverlay();
    InvalidateRect(g_hwnd, nullptr, FALSE);
    if (g_active) {
        if (g_config.overlayMode == mirino::kOverlayInjected) {
            std::wstring antiCheat;
            if (mirino::FindRunningAntiCheat(&antiCheat)) {
                SetStatus(L"Anti-cheat rilevato (" + antiCheat +
                              L"): l'iniezione è bloccata. Usa l'overlay esterno.",
                          kColorError);
            } else {
                SetStatus(L"Overlay attivo: seleziona un processo e premi Inietta.", kColorSuccess);
            }
        } else {
            SetStatus(L"Overlay attivo (finestra esterna).", kColorSuccess);
        }
    } else {
        SetStatus(L"Overlay spento.", kColorMuted);
    }
}

void ConfigChanged() {
    RefreshPreview();
    if (g_active) {
        UpdateOverlay();
    } else {
        PublishShared();
    }
}

// ---------------------------------------------------------------------------
// Slider personalizzati (nessun controllo bianco di sistema)
// ---------------------------------------------------------------------------

int SliderIndex(HWND slider) {
    const int id = GetDlgCtrlID(slider);
    if (id < IDC_SLIDER_BASE || id >= IDC_SLIDER_BASE + kSliderCount) {
        return -1;
    }
    return id - IDC_SLIDER_BASE;
}

int SliderPosition(HWND slider) {
    return int(GetWindowLongPtrW(slider, GWLP_USERDATA));
}

void SliderSetPosition(HWND slider, int value, bool notify) {
    const int index = SliderIndex(slider);
    if (index < 0) {
        return;
    }
    const int clamped = std::clamp(value, kSliders[index].minRaw, kSliders[index].maxRaw);
    if (clamped == SliderPosition(slider)) {
        return;
    }
    SetWindowLongPtrW(slider, GWLP_USERDATA, clamped);
    InvalidateRect(slider, nullptr, FALSE);
    if (notify) {
        SendMessageW(GetParent(slider), WM_HSCROLL, MAKEWPARAM(SB_THUMBTRACK, clamped),
                     LPARAM(slider));
    }
}

void SliderUpdateFromMouse(HWND slider, int mouseX) {
    const int index = SliderIndex(slider);
    if (index < 0) {
        return;
    }
    RECT client{};
    GetClientRect(slider, &client);
    const int padding = Scale(8);
    const int left = padding;
    const int right = std::max(left + 1, int(client.right) - padding);
    const int x = std::clamp(mouseX, left, right);
    const int raw = kSliders[index].minRaw +
                    (kSliders[index].maxRaw - kSliders[index].minRaw) * (x - left) / (right - left);
    SliderSetPosition(slider, raw, true);
}

void PaintSlider(HWND slider, HDC dc) {
    RECT client{};
    GetClientRect(slider, &client);
    FillRect(dc, &client, g_panelBrush);

    const int index = SliderIndex(slider);
    if (index < 0) {
        return;
    }
    const int minimum = kSliders[index].minRaw;
    const int maximum = kSliders[index].maxRaw;
    const int value = SliderPosition(slider);
    const int padding = Scale(8);
    const int trackHeight = Scale(5);
    const int centerY = int(client.bottom) / 2;
    RECT track{padding, centerY - trackHeight / 2, client.right - padding,
               centerY - trackHeight / 2 + trackHeight};

    HGDIOBJ oldBrush = SelectObject(dc, g_trackBrush);
    HGDIOBJ oldPen = SelectObject(dc, GetStockObject(NULL_PEN));
    RoundRect(dc, track.left, track.top, track.right, track.bottom, trackHeight, trackHeight);

    const int span = std::max(1, int(track.right - track.left));
    const int x = track.left + (value - minimum) * span / std::max(1, maximum - minimum);
    if (x > track.left + 1) {
        SelectObject(dc, g_accentBrush);
        RoundRect(dc, track.left, track.top, x, track.bottom, trackHeight, trackHeight);
    }

    const int radius = Scale(7);
    SelectObject(dc, g_accentBrush);
    Ellipse(dc, x - radius, centerY - radius, x + radius, centerY + radius);
    SelectObject(dc, g_panelBrush);
    const int inner = Scale(2);
    Ellipse(dc, x - inner, centerY - inner, x + inner, centerY + inner);

    if (GetFocus() == slider) {
        SelectObject(dc, g_accentPen);
        SelectObject(dc, GetStockObject(NULL_BRUSH));
        const int ring = radius + Scale(3);
        Ellipse(dc, x - ring, centerY - ring, x + ring, centerY + ring);
    }

    SelectObject(dc, oldBrush);
    SelectObject(dc, oldPen);
}

LRESULT CALLBACK SliderWindowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
        case WM_PAINT: {
            PAINTSTRUCT paint{};
            HDC dc = BeginPaint(hwnd, &paint);
            PaintSlider(hwnd, dc);
            EndPaint(hwnd, &paint);
            return 0;
        }
        case WM_ERASEBKGND:
            return 1;
        case kSliderSet:
            SliderSetPosition(hwnd, int(wParam), false);
            return 0;
        case kSliderGet:
            return SliderPosition(hwnd);
        case WM_LBUTTONDOWN:
            SetFocus(hwnd);
            SetCapture(hwnd);
            SliderUpdateFromMouse(hwnd, GET_X_LPARAM(lParam));
            return 0;
        case WM_MOUSEMOVE:
            if (GetCapture() == hwnd) {
                SliderUpdateFromMouse(hwnd, GET_X_LPARAM(lParam));
            }
            return 0;
        case WM_LBUTTONUP:
            if (GetCapture() == hwnd) {
                SliderUpdateFromMouse(hwnd, GET_X_LPARAM(lParam));
                ReleaseCapture();
            }
            return 0;
        case WM_MOUSEWHEEL: {
            const int steps = GET_WHEEL_DELTA_WPARAM(wParam) / WHEEL_DELTA;
            const int step = (GetKeyState(VK_SHIFT) & 0x8000) ? 10 : 1;
            SliderSetPosition(hwnd, SliderPosition(hwnd) + steps * step, true);
            return 0;
        }
        case WM_KEYDOWN: {
            const int index = SliderIndex(hwnd);
            if (index < 0) {
                return 0;
            }
            const int step = (GetKeyState(VK_SHIFT) & 0x8000) ? 10 : 1;
            int value = SliderPosition(hwnd);
            switch (wParam) {
                case VK_LEFT:
                case VK_DOWN:
                    value -= step;
                    break;
                case VK_RIGHT:
                case VK_UP:
                    value += step;
                    break;
                case VK_HOME:
                    value = kSliders[index].minRaw;
                    break;
                case VK_END:
                    value = kSliders[index].maxRaw;
                    break;
                default:
                    return DefWindowProcW(hwnd, message, wParam, lParam);
            }
            SliderSetPosition(hwnd, value, true);
            return 0;
        }
        case WM_GETDLGCODE:
            return DLGC_WANTARROWS;
        case WM_SETFOCUS:
        case WM_KILLFOCUS:
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        case WM_SETCURSOR:
            if (g_handCursor) {
                SetCursor(g_handCursor);
                return TRUE;
            }
            break;
        default:
            break;
    }
    return DefWindowProcW(hwnd, message, wParam, lParam);
}

void RegisterSliderClass() {
    static bool registered = false;
    if (registered) {
        return;
    }
    WNDCLASSEXW windowClass{};
    windowClass.cbSize = sizeof(windowClass);
    windowClass.style = CS_HREDRAW | CS_VREDRAW;
    windowClass.lpfnWndProc = SliderWindowProc;
    windowClass.hInstance = g_instance;
    windowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    windowClass.lpszClassName = L"ReCrosshairSlider";
    RegisterClassExW(&windowClass);
    registered = true;
}

// ---------------------------------------------------------------------------
// UI
// ---------------------------------------------------------------------------

void RefreshVisibility() {
    for (HWND control : g_tab0Controls) {
        ShowWindow(control, g_tabIndex == 0 ? SW_SHOW : SW_HIDE);
    }
    for (HWND control : g_tab1Controls) {
        ShowWindow(control, g_tabIndex == 1 ? SW_SHOW : SW_HIDE);
    }
    if (g_tabIndex == 0) {
        const bool code = g_config.source == mirino::kSourceCode;
        for (HWND control : g_codeControls) {
            ShowWindow(control, code ? SW_SHOW : SW_HIDE);
        }
        for (HWND control : g_imageControls) {
            ShowWindow(control, code ? SW_HIDE : SW_SHOW);
        }
    }
}

void ApplyConfigToControls(bool updateCodeText) {
    if (updateCodeText) {
        SetWindowTextW(GetDlgItem(g_hwnd, IDC_EDIT_CODE), g_codeText.c_str());
    }
    SetWindowTextW(GetDlgItem(g_hwnd, IDC_EDIT_IMAGE), mirino::GetImagePath(g_config).c_str());

    for (int i = 0; i < kSliderCount; ++i) {
        HWND slider = GetDlgItem(g_hwnd, IDC_SLIDER_BASE + i);
        if (!slider) {
            continue;
        }
        const int raw = SliderRawFromConfig(i);
        SendMessageW(slider, kSliderSet, WPARAM(raw), 0);
        SetWindowTextW(GetDlgItem(g_hwnd, IDC_SLIDER_VALUE_BASE + i), FormatSlider(i, raw).c_str());
    }

    SendMessageW(GetDlgItem(g_hwnd, IDC_COMBO_SHAPE), CB_SETCURSEL,
                 WPARAM(std::clamp(g_config.shape, 0, 3)), 0);

    const int toggleButtons[] = {IDC_RADIO_CODE, IDC_RADIO_IMAGE, IDC_RADIO_EXTERNAL,
                                 IDC_RADIO_INJECTED, IDC_CHK_TSTYLE, IDC_CHK_OUTER,
                                 IDC_CHK_RESSCALE, IDC_BTN_COLOR, IDC_BTN_OUTLINE_COLOR};
    for (int id : toggleButtons) {
        InvalidateRect(GetDlgItem(g_hwnd, id), nullptr, TRUE);
    }

    HWND mono = GetDlgItem(g_hwnd, IDC_COMBO_MONITOR);
    if (mono && !g_monitors.empty()) {
        g_config.monitorIndex = std::clamp(g_config.monitorIndex, 0, int(g_monitors.size()) - 1);
        SendMessageW(mono, CB_SETCURSEL, WPARAM(g_config.monitorIndex), 0);
    }

    UpdateToggleButton();
    RefreshVisibility();
}

void CreateUi() {
    RegisterSliderClass();

    Control(L"BUTTON", L"Crosshair", WS_TABSTOP | BS_OWNERDRAW, IDC_TAB_CROSSHAIR);
    Control(L"BUTTON", L"Overlay", WS_TABSTOP | BS_OWNERDRAW, IDC_TAB_OVERLAY);

    // --- Scheda Crosshair ---
    Track(g_tab0Controls,
          Control(L"BUTTON", L"Codice", WS_TABSTOP | BS_OWNERDRAW, IDC_RADIO_CODE));
    Track(g_tab0Controls,
          Control(L"BUTTON", L"Immagine", WS_TABSTOP | BS_OWNERDRAW, IDC_RADIO_IMAGE));

    Track(g_codeControls,
          Control(L"EDIT", g_codeText.c_str(), WS_TABSTOP | WS_GROUP | ES_AUTOHSCROLL | WS_BORDER,
                  IDC_EDIT_CODE));
    Track(g_codeControls, Control(L"BUTTON", L"Importa", WS_TABSTOP | BS_OWNERDRAW, IDC_BTN_IMPORT));
    Track(g_imageControls,
          Control(L"EDIT", L"", WS_TABSTOP | WS_GROUP | ES_AUTOHSCROLL | ES_READONLY | WS_BORDER,
                  IDC_EDIT_IMAGE));
    Track(g_imageControls, Control(L"BUTTON", L"Sfoglia...", WS_TABSTOP | BS_OWNERDRAW, IDC_BTN_BROWSE));

    if (!g_codeControls.empty()) g_tab0Controls.push_back(g_codeControls[0]);
    if (g_codeControls.size() > 1) g_tab0Controls.push_back(g_codeControls[1]);
    if (!g_imageControls.empty()) g_tab0Controls.push_back(g_imageControls[0]);
    if (g_imageControls.size() > 1) g_tab0Controls.push_back(g_imageControls[1]);

    Track(g_tab0Controls, Control(L"STATIC", L"Pronto. Incolla un codice e premi Importa.",
                                  SS_LEFT | SS_NOPREFIX, IDC_STATIC_IMPORT));
    Track(g_tab0Controls, Control(L"STATIC", L"ASPETTO", SS_LEFT | SS_NOPREFIX, IDC_STATIC_APPEARANCE));

    for (int i = 0; i < kSliderCount; ++i) {
        Track(g_tab0Controls,
              Control(L"STATIC", kSliders[i].label, SS_LEFT | SS_NOPREFIX,
                      IDC_SLIDER_LABEL_BASE + i));
        Track(g_tab0Controls,
              Control(L"ReCrosshairSlider", L"", WS_TABSTOP, IDC_SLIDER_BASE + i));
        Track(g_tab0Controls,
              Control(L"STATIC", L"", SS_RIGHT | SS_NOPREFIX, IDC_SLIDER_VALUE_BASE + i));
    }

    Track(g_tab0Controls,
          Control(L"BUTTON", L"Colore principale", WS_TABSTOP | BS_OWNERDRAW, IDC_BTN_COLOR));
    Track(g_tab0Controls,
          Control(L"BUTTON", L"Colore contorno", WS_TABSTOP | BS_OWNERDRAW, IDC_BTN_OUTLINE_COLOR));
    Track(g_tab0Controls,
          Control(L"BUTTON", L"Stile T", WS_TABSTOP | BS_OWNERDRAW, IDC_CHK_TSTYLE));
    Track(g_tab0Controls,
          Control(L"BUTTON", L"Linee esterne", WS_TABSTOP | BS_OWNERDRAW, IDC_CHK_OUTER));
    Track(g_tab0Controls,
          Control(L"STATIC", L"Forma", SS_LEFT | SS_NOPREFIX, IDC_STATIC_SHAPE));
    HWND shapeCombo = Control(L"COMBOBOX", L"",
                              WS_TABSTOP | CBS_DROPDOWNLIST | CBS_OWNERDRAWFIXED |
                                  CBS_HASSTRINGS | WS_VSCROLL,
                              IDC_COMBO_SHAPE);
    Track(g_tab0Controls, shapeCombo);
    if (shapeCombo) {
        SendMessageW(shapeCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Croce"));
        SendMessageW(shapeCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Cerchio"));
        SendMessageW(shapeCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Quadrato"));
        SendMessageW(shapeCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Solo punto"));
    }
    Track(g_tab0Controls,
          Control(L"BUTTON", L"Scala con la risoluzione", WS_TABSTOP | BS_OWNERDRAW,
                  IDC_CHK_RESSCALE));
    Track(g_tab0Controls,
          Control(L"BUTTON", L"Ripristina", WS_TABSTOP | BS_OWNERDRAW, IDC_BTN_RESET));

    // --- Scheda Overlay ---
    Track(g_tab1Controls,
          Control(L"BUTTON", L"Esterna", WS_TABSTOP | BS_OWNERDRAW, IDC_RADIO_EXTERNAL));
    Track(g_tab1Controls,
          Control(L"BUTTON", L"Iniettata", WS_TABSTOP | BS_OWNERDRAW, IDC_RADIO_INJECTED));

    Track(g_tab1Controls,
          Control(L"STATIC", L"Monitor", SS_LEFT | SS_NOPREFIX, IDC_STATIC_MONITOR));
    Track(g_tab1Controls,
          Control(L"COMBOBOX", L"",
                  WS_TABSTOP | WS_GROUP | CBS_DROPDOWNLIST | CBS_OWNERDRAWFIXED | CBS_HASSTRINGS |
                      WS_VSCROLL,
                  IDC_COMBO_MONITOR));
    Track(g_tab1Controls,
          Control(L"BUTTON", L"Aggiorna", WS_TABSTOP | BS_OWNERDRAW, IDC_BTN_REFRESH_MONITORS));

    Track(g_tab1Controls,
          Control(L"STATIC", L"Processo", SS_LEFT | SS_NOPREFIX, IDC_STATIC_PROCESS));
    Track(g_tab1Controls,
          Control(L"COMBOBOX", L"",
                  WS_TABSTOP | WS_GROUP | CBS_DROPDOWNLIST | CBS_OWNERDRAWFIXED | CBS_HASSTRINGS |
                      WS_VSCROLL,
                  IDC_COMBO_PROCESS));
    Track(g_tab1Controls,
          Control(L"BUTTON", L"Aggiorna", WS_TABSTOP | BS_OWNERDRAW, IDC_BTN_REFRESH_PROCESSES));

    Track(g_tab1Controls,
          Control(L"BUTTON", L"Inietta nel processo", WS_TABSTOP | BS_OWNERDRAW, IDC_BTN_INJECT));
    Track(g_tab1Controls,
          Control(L"BUTTON", L"Avvia gioco e inietta...", WS_TABSTOP | BS_OWNERDRAW,
                  IDC_BTN_LAUNCH));
    Track(g_tab1Controls, Control(L"BUTTON", L"Attiva overlay", WS_TABSTOP | BS_OWNERDRAW,
                                  IDC_BTN_TOGGLE));

    Track(g_tab1Controls,
          Control(L"STATIC", kOverlayInfoText, SS_LEFT | SS_NOPREFIX, IDC_STATIC_INFO));

    Control(L"STATIC", L"", SS_LEFT | SS_NOPREFIX | SS_ENDELLIPSIS, IDC_STATIC_STATUS);
    Control(L"STATIC",
            L"Chiudi la finestra: ReCrosshair resta nella tray. Usa l'icona in basso a destra per "
            L"attivare o disattivare il crosshair.",
            SS_LEFT | SS_NOPREFIX, IDC_STATIC_PREVIEW_HINT);

    ApplyFonts();
    SendMessageW(GetDlgItem(g_hwnd, IDC_EDIT_CODE), EM_SETCUEBANNER, TRUE,
                 reinterpret_cast<LPARAM>(L"Incolla qui il codice..."));
    RefreshMonitors();
    RefreshProcesses();
    ApplyConfigToControls(true);
    g_tabIndex = 0;
    RefreshVisibility();
    LayoutAll();

    const int nativeControls[] = {IDC_EDIT_CODE, IDC_EDIT_IMAGE, IDC_COMBO_SHAPE,
                                  IDC_COMBO_MONITOR, IDC_COMBO_PROCESS};
    for (int id : nativeControls) {
        HWND control = GetDlgItem(g_hwnd, id);
        if (control) {
            ThemeNativeControl(control, id == IDC_EDIT_CODE || id == IDC_EDIT_IMAGE
                                           ? L"DarkMode_Explorer"
                                           : L"DarkMode_CFD");
        }
    }
}

void LayoutAll() {
    const auto move = [](HWND control, int x, int y, int width, int height) {
        if (control) {
            MoveWindow(control, Scale(x), Scale(y), Scale(width), Scale(height), TRUE);
        }
    };

    // Tab a pillola
    move(GetDlgItem(g_hwnd, IDC_TAB_CROSSHAIR), 636, 90, 188, 36);
    move(GetDlgItem(g_hwnd, IDC_TAB_OVERLAY), 832, 90, 188, 36);

    // Scheda Crosshair
    move(GetDlgItem(g_hwnd, IDC_RADIO_CODE), 636, 138, 96, 30);
    move(GetDlgItem(g_hwnd, IDC_RADIO_IMAGE), 738, 138, 116, 30);
    move(GetDlgItem(g_hwnd, IDC_EDIT_CODE), 636, 176, 260, 30);
    move(GetDlgItem(g_hwnd, IDC_BTN_IMPORT), 904, 176, 116, 30);
    move(GetDlgItem(g_hwnd, IDC_EDIT_IMAGE), 636, 176, 260, 30);
    move(GetDlgItem(g_hwnd, IDC_BTN_BROWSE), 904, 176, 116, 30);
    move(GetDlgItem(g_hwnd, IDC_STATIC_IMPORT), 636, 214, 384, 34);
    move(GetDlgItem(g_hwnd, IDC_STATIC_APPEARANCE), 636, 254, 384, 16);

    for (int i = 0; i < kSliderCount; ++i) {
        const int y = 276 + i * 28;
        move(GetDlgItem(g_hwnd, IDC_SLIDER_LABEL_BASE + i), 636, y + 3, 92, 22);
        move(GetDlgItem(g_hwnd, IDC_SLIDER_BASE + i), 734, y + 1, 190, 24);
        move(GetDlgItem(g_hwnd, IDC_SLIDER_VALUE_BASE + i), 930, y + 3, 90, 22);
    }

    move(GetDlgItem(g_hwnd, IDC_BTN_COLOR), 636, 532, 186, 30);
    move(GetDlgItem(g_hwnd, IDC_BTN_OUTLINE_COLOR), 830, 532, 186, 30);
    move(GetDlgItem(g_hwnd, IDC_CHK_TSTYLE), 636, 572, 160, 24);
    move(GetDlgItem(g_hwnd, IDC_CHK_OUTER), 804, 572, 140, 24);
    move(GetDlgItem(g_hwnd, IDC_CHK_RESSCALE), 636, 600, 250, 24);
    move(GetDlgItem(g_hwnd, IDC_STATIC_SHAPE), 636, 634, 44, 20);
    move(GetDlgItem(g_hwnd, IDC_COMBO_SHAPE), 684, 630, 140, 200);
    move(GetDlgItem(g_hwnd, IDC_BTN_RESET), 884, 628, 132, 30);

    // Scheda Overlay
    move(GetDlgItem(g_hwnd, IDC_RADIO_EXTERNAL), 636, 138, 186, 34);
    move(GetDlgItem(g_hwnd, IDC_RADIO_INJECTED), 830, 138, 186, 34);
    move(GetDlgItem(g_hwnd, IDC_STATIC_MONITOR), 636, 190, 60, 20);
    move(GetDlgItem(g_hwnd, IDC_COMBO_MONITOR), 700, 186, 220, 200);
    move(GetDlgItem(g_hwnd, IDC_BTN_REFRESH_MONITORS), 928, 184, 88, 30);
    move(GetDlgItem(g_hwnd, IDC_STATIC_PROCESS), 636, 228, 60, 20);
    move(GetDlgItem(g_hwnd, IDC_COMBO_PROCESS), 700, 224, 220, 220);
    move(GetDlgItem(g_hwnd, IDC_BTN_REFRESH_PROCESSES), 928, 222, 88, 30);
    move(GetDlgItem(g_hwnd, IDC_BTN_INJECT), 636, 262, 186, 34);
    move(GetDlgItem(g_hwnd, IDC_BTN_LAUNCH), 830, 262, 186, 34);
    move(GetDlgItem(g_hwnd, IDC_BTN_TOGGLE), 636, 308, 380, 42);
    move(GetDlgItem(g_hwnd, IDC_STATIC_INFO), 636, 362, 380, 326);

    // Footer
    move(GetDlgItem(g_hwnd, IDC_STATIC_STATUS), 24, 708, 1012, 20);
    move(GetDlgItem(g_hwnd, IDC_STATIC_PREVIEW_HINT), 24, 730, 1012, 20);
}

RECT PreviewRect() {
    RECT rect{};
    rect.left = Scale(20);
    rect.top = Scale(76);
    rect.right = Scale(600);
    rect.bottom = Scale(696);
    return rect;
}

// ---------------------------------------------------------------------------
// Anteprima
// ---------------------------------------------------------------------------

void DrawBitmapAlpha(HDC dc, const mirino::Bitmap& bitmap, int x, int y, int width, int height) {
    if (bitmap.Empty() || width <= 0 || height <= 0) {
        return;
    }
    HDC memory = CreateCompatibleDC(dc);
    if (!memory) {
        return;
    }
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = bitmap.width;
    info.bmiHeader.biHeight = -bitmap.height;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;

    void* bits = nullptr;
    HBITMAP dib = CreateDIBSection(memory, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!dib || !bits) {
        if (dib) DeleteObject(dib);
        DeleteDC(memory);
        return;
    }
    std::memcpy(bits, bitmap.pixels.data(), bitmap.pixels.size() * sizeof(uint32_t));
    HGDIOBJ previous = SelectObject(memory, dib);

    BLENDFUNCTION blend{};
    blend.BlendOp = AC_SRC_OVER;
    blend.SourceConstantAlpha = 255;
    blend.AlphaFormat = AC_SRC_ALPHA;

    const int oldStretch = SetStretchBltMode(dc, HALFTONE);
    SetBrushOrgEx(dc, 0, 0, nullptr);
    AlphaBlend(dc, x, y, width, height, memory, 0, 0, bitmap.width, bitmap.height, blend);
    SetStretchBltMode(dc, oldStretch);

    SelectObject(memory, previous);
    DeleteObject(dib);
    DeleteDC(memory);
}

void FillRounded(HDC dc, const RECT& rect, int radius, HBRUSH fill, HPEN border) {
    HGDIOBJ oldBrush = SelectObject(dc, fill);
    HGDIOBJ oldPen = SelectObject(dc, border ? border : GetStockObject(NULL_PEN));
    RoundRect(dc, rect.left, rect.top, rect.right, rect.bottom, radius * 2, radius * 2);
    SelectObject(dc, oldBrush);
    SelectObject(dc, oldPen);
}

void DrawLabel(HDC dc, const wchar_t* text, RECT rect, COLORREF color, HFONT font, UINT flags) {
    HGDIOBJ oldFont = SelectObject(dc, font ? font : g_fonts.ui);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, color);
    DrawTextW(dc, text, -1, &rect, flags | DT_NOPREFIX);
    SelectObject(dc, oldFont);
}

void DrawHeader(HDC dc) {
    const int centerX = Scale(34);
    const int centerY = Scale(33);
    const int gap = Scale(4);
    const int arm = Scale(7);
    HGDIOBJ oldPen = SelectObject(dc, g_accentPen);
    MoveToEx(dc, centerX, centerY - gap - arm, nullptr);
    LineTo(dc, centerX, centerY - gap);
    MoveToEx(dc, centerX, centerY + gap, nullptr);
    LineTo(dc, centerX, centerY + gap + arm);
    MoveToEx(dc, centerX - gap - arm, centerY, nullptr);
    LineTo(dc, centerX - gap, centerY);
    MoveToEx(dc, centerX + gap, centerY, nullptr);
    LineTo(dc, centerX + gap + arm, centerY);
    HGDIOBJ oldBrush = SelectObject(dc, g_accentBrush);
    Ellipse(dc, centerX - Scale(2), centerY - Scale(2), centerX + Scale(2), centerY + Scale(2));
    SelectObject(dc, oldBrush);
    SelectObject(dc, oldPen);

    RECT brand{Scale(52), Scale(8), Scale(720), Scale(42)};
    DrawLabel(dc, L"ReCrosshair", brand, kColorText, g_fonts.brand,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    RECT subtitle{Scale(54), Scale(40), Scale(720), Scale(60)};
    DrawLabel(dc, L"OVERLAY CROSSHAIR", subtitle, kColorMuted, g_fonts.smallFont,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    const RECT pill{Scale(884), Scale(18), Scale(1020), Scale(46)};
    FillRounded(dc, pill, Scale(14), g_active ? g_accentBrush : g_surfaceBrush,
                g_active ? nullptr : g_borderPen);
    DrawLabel(dc, g_active ? L"CROSSHAIR ATTIVO" : L"CROSSHAIR SPENTO", pill,
              g_active ? kColorAccentInk : kColorMuted, g_fonts.smallFont,
              DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    oldPen = SelectObject(dc, g_borderPen);
    MoveToEx(dc, Scale(20), Scale(64), nullptr);
    LineTo(dc, Scale(1040), Scale(64));
    SelectObject(dc, oldPen);
}

void DrawRightCard(HDC dc) {
    const RECT card{Scale(620), Scale(76), Scale(1040), Scale(696)};
    FillRounded(dc, card, Scale(18), g_panelBrush, g_borderPen);
}

void DrawPreview(HDC dc) {
    const RECT panel = PreviewRect();
    FillRounded(dc, panel, Scale(18), g_previewBrush, g_borderPen);

    const int saved = SaveDC(dc);
    IntersectClipRect(dc, panel.left + 1, panel.top + 1, panel.right - 1, panel.bottom - 1);

    const int centerX = (panel.left + panel.right) / 2;
    const int centerY = (panel.top + panel.bottom) / 2 + Scale(8);

    HGDIOBJ oldPen = SelectObject(dc, g_gridPen);
    for (int offset = -6; offset <= 6; ++offset) {
        if (offset == 0) {
            continue;
        }
        const int x = centerX + Scale(48) * offset;
        if (x > panel.left && x < panel.right) {
            MoveToEx(dc, x, panel.top, nullptr);
            LineTo(dc, x, panel.bottom);
        }
        const int y = centerY + Scale(48) * offset;
        if (y > panel.top && y < panel.bottom) {
            MoveToEx(dc, panel.left, y, nullptr);
            LineTo(dc, panel.right, y);
        }
    }
    SelectObject(dc, g_centerPen);
    MoveToEx(dc, centerX - Scale(14), centerY, nullptr);
    LineTo(dc, centerX + Scale(14), centerY);
    MoveToEx(dc, centerX, centerY - Scale(14), nullptr);
    LineTo(dc, centerX, centerY + Scale(14));
    SelectObject(dc, oldPen);

    if (!g_previewBitmap.Empty()) {
        const int availableWidth = (panel.right - panel.left) - Scale(80);
        const int availableHeight = (panel.bottom - panel.top) - Scale(140);
        const float factor = std::min(
            1.0f, std::min(float(availableWidth) / float(g_previewBitmap.width),
                           float(availableHeight) / float(g_previewBitmap.height)));
        const int drawWidth = std::max(1, int(std::lround(g_previewBitmap.width * factor)));
        const int drawHeight = std::max(1, int(std::lround(g_previewBitmap.height * factor)));
        DrawBitmapAlpha(dc, g_previewBitmap, centerX - drawWidth / 2, centerY - drawHeight / 2,
                        drawWidth, drawHeight);
    } else {
        RECT message{panel.left + Scale(40), centerY - Scale(30), panel.right - Scale(40),
                     centerY + Scale(30)};
        const wchar_t* text = g_config.source == mirino::kSourceImage
                                  ? L"Immagine non caricata"
                                  : L"Nessuna linea attiva";
        DrawLabel(dc, text, message, kColorMuted, g_fonts.smallFont,
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }

    RECT title{panel.left + Scale(22), panel.top + Scale(16), panel.right - Scale(22),
               panel.top + Scale(38)};
    DrawLabel(dc, L"ANTEPRIMA", title, kColorMuted, g_fonts.smallFont,
              DT_LEFT | DT_SINGLELINE);
    RECT zoom{panel.left + Scale(22), panel.top + Scale(16), panel.right - Scale(22),
              panel.top + Scale(38)};
    DrawLabel(dc, L"2×", zoom, kColorAccent, g_fonts.smallFont,
              DT_RIGHT | DT_SINGLELINE);

    std::wstring description;
    if (g_config.source == mirino::kSourceImage) {
        description = g_previewBitmap.Empty()
                          ? L"Immagine: file non valido"
                          : L"Immagine: " + FileNameOf(mirino::GetImagePath(g_config));
    } else if (g_config.resolutionMode == mirino::kAbsolutePixels) {
        description = L"Pixel assoluti (come Valorant)";
    } else {
        description = L"Scala con la risoluzione (come CS2)";
    }

    RECT footer{panel.left + Scale(22), panel.bottom - Scale(42), panel.right - Scale(22),
                panel.bottom - Scale(16)};
    DrawLabel(dc, description.c_str(), footer, kColorMuted, g_fonts.smallFont,
              DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS);

    RestoreDC(dc, saved);
}

bool IsPrimaryButton(int id) {
    return id == IDC_BTN_IMPORT || id == IDC_BTN_INJECT || (id == IDC_BTN_TOGGLE && !g_active);
}

void DrawActionButton(const DRAWITEMSTRUCT* draw) {
    wchar_t text[128] = {};
    GetWindowTextW(draw->hwndItem, text, 128);
    const int id = int(draw->CtlID);
    const bool activeToggle = id == IDC_BTN_TOGGLE && g_active;
    const bool primary = IsPrimaryButton(id);
    const bool pressed = (draw->itemState & ODS_SELECTED) != 0;

    HBRUSH fill = primary ? g_accentBrush : g_surfaceBrush;
    HPEN border = primary ? nullptr : g_borderPen;
    COLORREF textColor = primary ? kColorAccentInk : kColorText;
    if (activeToggle) {
        fill = g_panelBrush;
        border = g_accentPen;
        textColor = kColorAccent;
    }
    HBRUSH temporary = nullptr;
    if (pressed) {
        temporary = CreateSolidBrush(primary ? RGB(66, 205, 170) : RGB(28, 39, 52));
        fill = temporary;
    }

    FillRounded(draw->hDC, draw->rcItem, Scale(10), fill, border);
    if (temporary) {
        DeleteObject(temporary);
    }
    DrawLabel(draw->hDC, text, draw->rcItem, textColor,
              id == IDC_BTN_IMPORT || id == IDC_BTN_TOGGLE ? g_fonts.bold : g_fonts.ui,
              DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    if (draw->itemState & ODS_FOCUS) {
        RECT focus = draw->rcItem;
        InflateRect(&focus, -Scale(3), -Scale(3));
        HGDIOBJ oldPen = SelectObject(draw->hDC, g_accentPen);
        HGDIOBJ oldBrush = SelectObject(draw->hDC, GetStockObject(NULL_BRUSH));
        RoundRect(draw->hDC, focus.left, focus.top, focus.right, focus.bottom, Scale(14),
                  Scale(14));
        SelectObject(draw->hDC, oldBrush);
        SelectObject(draw->hDC, oldPen);
    }
}

void DrawTabButton(const DRAWITEMSTRUCT* draw, bool selected) {
    wchar_t text[64] = {};
    GetWindowTextW(draw->hwndItem, text, 64);
    FillRounded(draw->hDC, draw->rcItem, Scale(14), selected ? g_accentBrush : g_surfaceBrush,
                selected ? nullptr : g_borderPen);
    DrawLabel(draw->hDC, text, draw->rcItem, selected ? kColorAccentInk : kColorMuted,
              selected ? g_fonts.bold : g_fonts.ui, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    if (draw->itemState & ODS_FOCUS) {
        RECT focus = draw->rcItem;
        InflateRect(&focus, -Scale(3), -Scale(3));
        HGDIOBJ oldPen = SelectObject(draw->hDC, selected ? g_borderPen : g_accentPen);
        HGDIOBJ oldBrush = SelectObject(draw->hDC, GetStockObject(NULL_BRUSH));
        RoundRect(draw->hDC, focus.left, focus.top, focus.right, focus.bottom, Scale(14),
                  Scale(14));
        SelectObject(draw->hDC, oldBrush);
        SelectObject(draw->hDC, oldPen);
    }
}

void DrawChoiceButton(const DRAWITEMSTRUCT* draw, bool selected) {
    wchar_t text[64] = {};
    GetWindowTextW(draw->hwndItem, text, 64);
    FillRounded(draw->hDC, draw->rcItem, Scale(10), selected ? g_accentBrush : g_surfaceBrush,
                selected ? nullptr : g_borderPen);
    DrawLabel(draw->hDC, text, draw->rcItem, selected ? kColorAccentInk : kColorMuted,
              selected ? g_fonts.bold : g_fonts.ui, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

void DrawCheckButton(const DRAWITEMSTRUCT* draw, bool checked) {
    wchar_t text[128] = {};
    GetWindowTextW(draw->hwndItem, text, 128);
    FillRect(draw->hDC, &draw->rcItem, g_panelBrush);

    const int box = Scale(18);
    const int centerY = (draw->rcItem.top + draw->rcItem.bottom) / 2;
    RECT boxRect{draw->rcItem.left, centerY - box / 2, draw->rcItem.left + box,
                 centerY - box / 2 + box};
    FillRounded(draw->hDC, boxRect, Scale(5), checked ? g_accentBrush : g_inputBrush,
                checked ? nullptr : g_borderPen);
    if (checked) {
        HPEN checkPen = CreatePen(PS_SOLID, std::max(1, Scale(2)), kColorAccentInk);
        HGDIOBJ oldPen = SelectObject(draw->hDC, checkPen);
        MoveToEx(draw->hDC, boxRect.left + Scale(4), centerY, nullptr);
        LineTo(draw->hDC, boxRect.left + Scale(8), boxRect.bottom - Scale(5));
        LineTo(draw->hDC, boxRect.right - Scale(4), boxRect.top + Scale(5));
        SelectObject(draw->hDC, oldPen);
        DeleteObject(checkPen);
    }

    RECT label{boxRect.right + Scale(10), draw->rcItem.top, draw->rcItem.right,
               draw->rcItem.bottom};
    DrawLabel(draw->hDC, text, label, kColorText, g_fonts.ui,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

    if (draw->itemState & ODS_FOCUS) {
        HGDIOBJ oldPen = SelectObject(draw->hDC, g_accentPen);
        HGDIOBJ oldBrush = SelectObject(draw->hDC, GetStockObject(NULL_BRUSH));
        RoundRect(draw->hDC, boxRect.left - 2, boxRect.top - 2, boxRect.right + 2,
                  boxRect.bottom + 2, Scale(7), Scale(7));
        SelectObject(draw->hDC, oldBrush);
        SelectObject(draw->hDC, oldPen);
    }
}

void DrawComboItem(const DRAWITEMSTRUCT* draw) {
    const bool listItem = int(draw->itemID) >= 0;
    const bool selected = listItem && (draw->itemState & ODS_SELECTED) != 0;
    FillRect(draw->hDC, &draw->rcItem, selected ? g_accentBrush : g_inputBrush);

    wchar_t text[720] = {};
    const LRESULT index = listItem ? LRESULT(draw->itemID)
                                   : SendMessageW(draw->hwndItem, CB_GETCURSEL, 0, 0);
    if (index >= 0) {
        SendMessageW(draw->hwndItem, CB_GETLBTEXT, WPARAM(index), LPARAM(text));
    }

    RECT label = draw->rcItem;
    label.left += Scale(8);
    label.right -= Scale(22);
    DrawLabel(draw->hDC, text, label, selected ? kColorAccentInk : kColorText, g_fonts.ui,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
}

void DrawColorButton(const DRAWITEMSTRUCT* draw, uint32_t color, const wchar_t* text) {
    FillRounded(draw->hDC, draw->rcItem, Scale(10), g_surfaceBrush, g_borderPen);

    RECT swatch = draw->rcItem;
    swatch.left += Scale(10);
    swatch.right = swatch.left + Scale(30);
    swatch.top += Scale(6);
    swatch.bottom -= Scale(6);
    HBRUSH brush = CreateSolidBrush(RGB(mirino::ColorR(color), mirino::ColorG(color),
                                       mirino::ColorB(color)));
    FillRounded(draw->hDC, swatch, Scale(5), brush, g_borderPen);
    DeleteObject(brush);

    RECT label = draw->rcItem;
    label.left = swatch.right + Scale(10);
    label.right -= Scale(6);
    DrawLabel(draw->hDC, text, label, kColorText, g_fonts.ui,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

    if (draw->itemState & ODS_FOCUS) {
        RECT focus = draw->rcItem;
        InflateRect(&focus, -Scale(2), -Scale(2));
        HGDIOBJ oldPen = SelectObject(draw->hDC, g_accentPen);
        HGDIOBJ oldBrush = SelectObject(draw->hDC, GetStockObject(NULL_BRUSH));
        RoundRect(draw->hDC, focus.left, focus.top, focus.right, focus.bottom, Scale(12),
                  Scale(12));
        SelectObject(draw->hDC, oldBrush);
        SelectObject(draw->hDC, oldPen);
    }
}

// ---------------------------------------------------------------------------
// Comandi
// ---------------------------------------------------------------------------

void ImportCodeFromEdit() {
    HWND edit = GetDlgItem(g_hwnd, IDC_EDIT_CODE);
    const int length = GetWindowTextLengthW(edit);
    if (length <= 0) {
        SetImportStatus(L"Incolla prima un codice crosshair.", kColorError);
        return;
    }
    std::wstring text(size_t(length) + 1, L'\0');
    GetWindowTextW(edit, text.data(), length + 1);
    text.resize(size_t(length));

    const mirino::ImportResult result = mirino::ImportCrosshairCode(WideToUtf8(text), g_config);
    if (!result.ok) {
        SetImportStatus(L"Import non riuscito: " + result.detail, kColorError);
        return;
    }

    g_config = result.config;
    g_codeText = text;
    ApplyConfigToControls(false);
    RefreshPreview();
    UpdateOverlay();
    SetImportStatus(result.source + L" importato. " + result.detail, kColorSuccess);
    SetStatus(L"Codice importato da " + result.source + L".", kColorSuccess);
    SaveSettings();
}

void BrowseImage() {
    wchar_t file[MAX_PATH] = {};
    OPENFILENAMEW dialog{};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = g_hwnd;
    dialog.lpstrFilter =
        L"Immagini (*.png;*.jpg;*.jpeg;*.bmp;*.gif;*.tif;*.tiff)\0*.png;*.jpg;*.jpeg;*.bmp;*.gif;*.tif;*.tiff\0"
        L"Tutti i file (*.*)\0*.*\0";
    dialog.lpstrFile = file;
    dialog.nMaxFile = MAX_PATH;
    dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    dialog.lpstrTitle = L"Scegli l'immagine del mirino";
    if (!GetOpenFileNameW(&dialog)) {
        return;
    }

    mirino::SetImagePath(&g_config, file);
    g_config.source = mirino::kSourceImage;
    SetWindowTextW(GetDlgItem(g_hwnd, IDC_EDIT_IMAGE), file);
    InvalidateRect(GetDlgItem(g_hwnd, IDC_RADIO_CODE), nullptr, TRUE);
    InvalidateRect(GetDlgItem(g_hwnd, IDC_RADIO_IMAGE), nullptr, TRUE);
    g_imageCachePath.clear();
    EnsureImageLoaded();
    RefreshVisibility();
    RefreshPreview();
    UpdateOverlay();
    SaveSettings();

    if (g_imageCache.Empty()) {
        SetImportStatus(L"Immagine non leggibile: scegli un PNG, JPG o BMP.", kColorError);
    } else {
        SetImportStatus(L"Immagine caricata: " + FileNameOf(file), kColorSuccess);
    }
}

void PickColor(bool outline) {
    static COLORREF customColors[16] = {};
    uint32_t current = outline ? g_config.outlineColor : g_config.color;
    CHOOSECOLORW dialog{};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = g_hwnd;
    dialog.rgbResult = RGB(mirino::ColorR(current), mirino::ColorG(current), mirino::ColorB(current));
    dialog.lpCustColors = customColors;
    dialog.Flags = CC_FULLOPEN | CC_RGBINIT;
    if (!ChooseColorW(&dialog)) {
        return;
    }
    const uint32_t color = mirino::MakeColor(GetRValue(dialog.rgbResult), GetGValue(dialog.rgbResult),
                                             GetBValue(dialog.rgbResult), mirino::ColorA(current));
    if (outline) {
        g_config.outlineColor = color;
    } else {
        g_config.color = color;
    }
    InvalidateRect(GetDlgItem(g_hwnd, IDC_BTN_COLOR), nullptr, TRUE);
    InvalidateRect(GetDlgItem(g_hwnd, IDC_BTN_OUTLINE_COLOR), nullptr, TRUE);
    g_config.outline = g_config.outlineSize > 0.01f ? 1 : 0;
    ConfigChanged();
    SaveSettings();
}

void ResetAppearance() {
    mirino::CrosshairConfig defaults;
    mirino::DefaultConfig(&defaults);
    defaults.source = g_config.source;
    defaults.monitorIndex = g_config.monitorIndex;
    defaults.overlayMode = g_config.overlayMode;
    mirino::SetImagePath(&defaults, mirino::GetImagePath(g_config));
    g_config = defaults;
    g_codeText.clear();
    ApplyConfigToControls(true);
    RefreshPreview();
    UpdateOverlay();
    SetStatus(L"Crosshair ripristinato ai valori predefiniti.", kColorMuted);
}

void InjectIntoSelectedProcess() {
    HWND combo = GetDlgItem(g_hwnd, IDC_COMBO_PROCESS);
    const LRESULT selection = SendMessageW(combo, CB_GETCURSEL, 0, 0);
    if (selection < 0) {
        SetStatus(L"Seleziona prima un processo dall'elenco.", kColorError);
        return;
    }
    const LRESULT itemData = SendMessageW(combo, CB_GETITEMDATA, WPARAM(selection), 0);
    if (itemData == CB_ERR || itemData == 0) {
        SetStatus(L"Processo non valido.", kColorError);
        return;
    }
    const DWORD pid = DWORD(itemData);

    std::wstring antiCheat;
    if (mirino::FindRunningAntiCheat(&antiCheat)) {
        SetStatus(L"Anti-cheat rilevato (" + antiCheat +
                      L"): iniezione bloccata. Usa l'overlay esterno.",
                  kColorError);
        return;
    }

    HANDLE query = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!query) {
        SetStatus(L"Non riesco a verificare il processo (errore " + std::to_wstring(GetLastError()) +
                      L"). Iniezione bloccata per sicurezza.",
                  kColorError);
        return;
    }
    const std::wstring targetName = ProcessImageName(query);
    BOOL wow64 = FALSE;
    IsWow64Process(query, &wow64);
    CloseHandle(query);

    if (targetName.empty()) {
        SetStatus(L"Impossibile identificare il processo: iniezione bloccata per sicurezza.",
                  kColorError);
        return;
    }
    if (mirino::IsProtectedGameName(targetName)) {
        SetStatus(L"\"" + targetName +
                      L"\" usa un anti-cheat: iniezione bloccata. Usa l'overlay esterno.",
                  kColorError);
        return;
    }
    if (wow64) {
        SetStatus(L"Il processo è a 32 bit: ReCrosshair supporta solo giochi a 64 bit.", kColorError);
        return;
    }

    const std::wstring message =
        L"Stai per iniettare ReCrosshairHook.dll in \"" + targetName +
        L"\".\n\nL'iniezione può essere rilevata dagli anti-cheat e causare la sospensione "
        L"o il ban dell'account. Usala solo su giochi senza anti-cheat.\n\nContinuare?";
    if (MessageBoxW(g_hwnd, message.c_str(), L"ReCrosshair — conferma iniezione",
                    MB_ICONWARNING | MB_YESNO | MB_DEFBUTTON2) != IDYES) {
        SetStatus(L"Iniezione annullata.", kColorMuted);
        return;
    }

    HANDLE process = OpenProcess(PROCESS_CREATE_THREAD | PROCESS_QUERY_INFORMATION |
                                     PROCESS_VM_OPERATION | PROCESS_VM_WRITE | PROCESS_VM_READ,
                                 FALSE, pid);
    if (!process) {
        SetStatus(L"Accesso al processo negato (errore " + std::to_wstring(GetLastError()) +
                      L"). Avvia ReCrosshair come amministratore o usa l'overlay esterno.",
                  kColorError);
        return;
    }

    std::wstring error;
    const bool injected = mirino::InjectDllIntoProcess(process, HookDllPath(), &error);
    CloseHandle(process);

    if (!injected) {
        SetStatus(L"Iniezione bloccata: " + error, kColorError);
        return;
    }

    g_config.overlayMode = mirino::kOverlayInjected;
    InvalidateRect(GetDlgItem(g_hwnd, IDC_RADIO_EXTERNAL), nullptr, TRUE);
    InvalidateRect(GetDlgItem(g_hwnd, IDC_RADIO_INJECTED), nullptr, TRUE);
    g_active = true;
    UpdateToggleButton();
    UpdateOverlay();
    SetStatus(L"DLL iniettata nel PID " + std::to_wstring(pid) + L". Overlay attivo.",
              kColorSuccess);
    SaveSettings();
}

void LaunchAndInjectFromDialog() {
    wchar_t file[MAX_PATH] = {};
    OPENFILENAMEW dialog{};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = g_hwnd;
    dialog.lpstrFilter = L"Eseguibili (*.exe)\0*.exe\0Tutti i file (*.*)\0*.*\0";
    dialog.lpstrFile = file;
    dialog.nMaxFile = MAX_PATH;
    dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    dialog.lpstrTitle = L"Scegli il gioco da avviare";
    if (!GetOpenFileNameW(&dialog)) {
        return;
    }

    std::wstring antiCheat;
    if (mirino::FindRunningAntiCheat(&antiCheat)) {
        SetStatus(L"Anti-cheat rilevato (" + antiCheat +
                      L"): iniezione bloccata. Usa l'overlay esterno.",
                  kColorError);
        return;
    }
    const std::wstring targetName = FileNameOf(file);
    if (mirino::IsProtectedGameName(targetName)) {
        SetStatus(L"\"" + targetName +
                      L"\" usa un anti-cheat: iniezione bloccata. Usa l'overlay esterno.",
                  kColorError);
        return;
    }

    const std::wstring message =
        L"Stai per avviare \"" + targetName + L"\" e iniettare ReCrosshairHook.dll.\n\n"
        L"L'iniezione può essere rilevata dagli anti-cheat e causare la sospensione o il ban "
        L"dell'account. Usala solo su giochi senza anti-cheat.\n\nContinuare?";
    if (MessageBoxW(g_hwnd, message.c_str(), L"ReCrosshair — conferma avvio e iniezione",
                    MB_ICONWARNING | MB_YESNO | MB_DEFBUTTON2) != IDYES) {
        SetStatus(L"Avvio annullato.", kColorMuted);
        return;
    }

    DWORD pid = 0;
    std::wstring error;
    if (!mirino::LaunchAndInject(file, HookDllPath(), &pid, &error)) {
        SetStatus(L"Avvio/iniezione: " + error, kColorError);
        return;
    }

    g_config.overlayMode = mirino::kOverlayInjected;
    InvalidateRect(GetDlgItem(g_hwnd, IDC_RADIO_EXTERNAL), nullptr, TRUE);
    InvalidateRect(GetDlgItem(g_hwnd, IDC_RADIO_INJECTED), nullptr, TRUE);
    g_active = true;
    UpdateToggleButton();
    UpdateOverlay();
    RefreshProcesses();
    SetStatus(L"Gioco avviato (PID " + std::to_wstring(pid) + L") con overlay iniettato.",
              kColorSuccess);
    SaveSettings();
}

// ---------------------------------------------------------------------------
// Finestra
// ---------------------------------------------------------------------------

void LayoutAndResizeClient(HWND hwnd) {
    RECT rect{0, 0, Scale(kClientWidth), Scale(kClientHeight)};
    AdjustWindowRectEx(&rect, GetWindowLongW(hwnd, GWL_STYLE), FALSE,
                       DWORD(GetWindowLongW(hwnd, GWL_EXSTYLE)));
    SetWindowPos(hwnd, nullptr, 0, 0, rect.right - rect.left, rect.bottom - rect.top,
                 SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    LayoutAll();
}

void CenterMainWindow(HWND hwnd) {
    RECT window{};
    GetWindowRect(hwnd, &window);
    MONITORINFO info{};
    info.cbSize = sizeof(info);
    if (GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTOPRIMARY), &info)) {
        const int width = window.right - window.left;
        const int height = window.bottom - window.top;
        const int x = info.rcWork.left + (info.rcWork.right - info.rcWork.left - width) / 2;
        const int y = info.rcWork.top + (info.rcWork.bottom - info.rcWork.top - height) / 2;
        SetWindowPos(hwnd, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    }
}

void EnableDarkApplicationMode() {
    HMODULE uxtheme = LoadLibraryW(L"uxtheme.dll");
    if (!uxtheme) {
        return;
    }
    using SetPreferredAppModeFn = int(WINAPI*)(int);
    auto setPreferred = reinterpret_cast<SetPreferredAppModeFn>(
        GetProcAddress(uxtheme, MAKEINTRESOURCEA(135)));
    if (setPreferred) {
        setPreferred(2);  // ForceDark
    }
}

LRESULT CALLBACK ComboSubclassProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam,
                                   UINT_PTR, DWORD_PTR) {
    const LRESULT result = DefSubclassProc(hwnd, message, wParam, lParam);
    if (message == WM_PAINT) {
        HDC dc = GetDC(hwnd);
        if (dc) {
            RECT client{};
            GetClientRect(hwnd, &client);
            const int arrowWidth = Scale(26);
            RECT arrow{client.right - arrowWidth, 1, client.right - 1, client.bottom - 1};
            FillRect(dc, &arrow, g_inputBrush);

            HGDIOBJ oldPen = SelectObject(dc, g_borderPen);
            MoveToEx(dc, arrow.left, 1, nullptr);
            LineTo(dc, arrow.left, client.bottom - 1);

            HPEN chevron = CreatePen(PS_SOLID, std::max(1, Scale(2)), kColorMuted);
            SelectObject(dc, chevron);
            const int centerX = (arrow.left + arrow.right) / 2;
            const int centerY = (client.top + client.bottom) / 2;
            MoveToEx(dc, centerX - Scale(4), centerY - Scale(2), nullptr);
            LineTo(dc, centerX, centerY + Scale(2));
            LineTo(dc, centerX + Scale(4), centerY - Scale(2));
            SelectObject(dc, oldPen);
            DeleteObject(chevron);
            ReleaseDC(hwnd, dc);
        }
    }
    return result;
}

void ThemeNativeControl(HWND control, const wchar_t* theme) {
    if (!control) {
        return;
    }
    using AllowDarkModeForWindowFn = BOOL(WINAPI*)(HWND, BOOL);
    HMODULE uxtheme = GetModuleHandleW(L"uxtheme.dll");
    if (!uxtheme) {
        uxtheme = LoadLibraryW(L"uxtheme.dll");
    }
    if (uxtheme) {
        auto allowDark = reinterpret_cast<AllowDarkModeForWindowFn>(
            GetProcAddress(uxtheme, MAKEINTRESOURCEA(133)));
        if (allowDark) {
            allowDark(control, TRUE);
        }
    }
    SetWindowTheme(control, theme, nullptr);
    const int id = GetDlgCtrlID(control);
    if (id == IDC_COMBO_SHAPE || id == IDC_COMBO_MONITOR || id == IDC_COMBO_PROCESS) {
        SetWindowSubclass(control, ComboSubclassProc, 1, 0);
    }
}

void EnableDarkTitleBar(HWND hwnd) {
    BOOL dark = TRUE;
    DwmSetWindowAttribute(hwnd, 20, &dark, sizeof(dark));
    DwmSetWindowAttribute(hwnd, 19, &dark, sizeof(dark));
    int corner = 2;  // DWMWCP_ROUND su Windows 11
    DwmSetWindowAttribute(hwnd, 33, &corner, sizeof(corner));
}

void AddTrayIcon(HWND hwnd) {
    if (g_trayAdded) {
        return;
    }
    ZeroMemory(&g_trayIcon, sizeof(g_trayIcon));
    g_trayIcon.cbSize = sizeof(g_trayIcon);
    g_trayIcon.hWnd = hwnd;
    g_trayIcon.uID = kTrayIconId;
    g_trayIcon.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    g_trayIcon.uCallbackMessage = kTrayCallback;
    g_trayIcon.hIcon = g_appIcon ? g_appIcon : LoadIconW(nullptr, IDI_APPLICATION);
    wcscpy_s(g_trayIcon.szTip, L"ReCrosshair — crosshair spento");
    g_trayAdded = Shell_NotifyIconW(NIM_ADD, &g_trayIcon) != FALSE;
    if (g_trayAdded) {
        UpdateTrayTip();
    }
}

void UpdateTrayTip() {
    if (!g_trayAdded) {
        return;
    }
    wchar_t tip[128] = {};
    swprintf_s(tip, L"ReCrosshair — crosshair %s", g_active ? L"attivo" : L"spento");
    NOTIFYICONDATAW data = g_trayIcon;
    data.uFlags = NIF_TIP;
    wcscpy_s(data.szTip, tip);
    Shell_NotifyIconW(NIM_MODIFY, &data);
    wcscpy_s(g_trayIcon.szTip, tip);
}

void RemoveTrayIcon() {
    if (!g_trayAdded) {
        return;
    }
    NOTIFYICONDATAW data = g_trayIcon;
    data.uFlags = 0;
    Shell_NotifyIconW(NIM_DELETE, &data);
    g_trayAdded = false;
}

void ShowTrayBalloon() {
    if (!g_trayAdded) {
        return;
    }
    NOTIFYICONDATAW data = g_trayIcon;
    data.uFlags = NIF_INFO;
    data.dwInfoFlags = NIIF_INFO;
    wcscpy_s(data.szInfoTitle, L"ReCrosshair resta in background");
    wcscpy_s(data.szInfo, L"Usa l'icona nella tray per attivare o disattivare il crosshair.");
    Shell_NotifyIconW(NIM_MODIFY, &data);
}

void ShowMainWindow(HWND hwnd) {
    ShowWindow(hwnd, SW_SHOW);
    if (IsIconic(hwnd)) {
        ShowWindow(hwnd, SW_RESTORE);
    }
    SetForegroundWindow(hwnd);
    InvalidateRect(hwnd, nullptr, FALSE);
}

void ShowTrayMenu(HWND hwnd) {
    HMENU menu = CreatePopupMenu();
    if (!menu) {
        return;
    }
    AppendMenuW(menu, MF_STRING, kMenuShow, L"Apri ReCrosshair");
    SetMenuDefaultItem(menu, kMenuShow, FALSE);
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING | (g_active ? MF_CHECKED : MF_UNCHECKED), kMenuToggle,
                g_active ? L"Disattiva crosshair" : L"Attiva crosshair");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, kMenuExit, L"Esci");

    POINT point{};
    GetCursorPos(&point);
    SetForegroundWindow(hwnd);
    const UINT command = UINT(TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, point.x,
                                             point.y, 0, hwnd, nullptr));
    DestroyMenu(menu);
    PostMessageW(hwnd, WM_NULL, 0, 0);

    if (command == kMenuShow) {
        ShowMainWindow(hwnd);
    } else if (command == kMenuToggle) {
        ToggleOverlay();
    } else if (command == kMenuExit) {
        g_exiting = true;
        PostMessageW(hwnd, WM_CLOSE, 0, 0);
    }
}

LRESULT CALLBACK MainWndProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
        case WM_CREATE: {
            g_hwnd = hwnd;
            g_dpi = int(GetDpiForWindow(hwnd));
            if (g_dpi <= 0) {
                g_dpi = 96;
            }
            g_taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
            CreateFonts();
            CreateBrushes();
            CreateUi();
            HookDllPath();  // nella build standalone estrae la DLL incorporata
            RefreshPreview();
            std::wstring antiCheat;
            if (mirino::FindRunningAntiCheat(&antiCheat)) {
                SetStatus(L"Anti-cheat rilevato (" + antiCheat +
                              L"): usa l'overlay esterno. L'iniezione è bloccata.",
                          kColorMuted);
            } else {
                SetStatus(L"Overlay spento. Apri la scheda Overlay o usa l'icona nella tray.",
                          kColorMuted);
            }
            SetImportStatus(L"Pronto. Incolla un codice e premi Importa.", kColorMuted);
            EnableDarkTitleBar(hwnd);
            AddTrayIcon(hwnd);
            SetTimer(hwnd, kTopmostTimer, 2000, nullptr);
            return 0;
        }

        case WM_SIZE:
            if (g_hwnd) {
                LayoutAll();
            }
            return 0;

        case WM_DPICHANGED: {
            g_dpi = int(HIWORD(wParam));
            if (g_dpi <= 0) {
                g_dpi = 96;
            }
            RecreateFonts();
            LayoutAndResizeClient(hwnd);
            RefreshPreview();
            InvalidateRect(hwnd, nullptr, TRUE);
            return 0;
        }

        case WM_PAINT: {
            PAINTSTRUCT paint{};
            HDC dc = BeginPaint(hwnd, &paint);
            RECT client{};
            GetClientRect(hwnd, &client);
            FillRect(dc, &client, g_backgroundBrush);
            DrawRightCard(dc);
            DrawPreview(dc);
            DrawHeader(dc);
            EndPaint(hwnd, &paint);
            return 0;
        }

        case WM_ERASEBKGND:
            return 1;

        case WM_CTLCOLORSTATIC: {
            HDC dc = reinterpret_cast<HDC>(wParam);
            HWND control = reinterpret_cast<HWND>(lParam);
            const int id = GetDlgCtrlID(control);
            SetBkMode(dc, TRANSPARENT);
            if (id == IDC_EDIT_IMAGE) {
                SetTextColor(dc, kColorText);
                SetBkColor(dc, kColorInput);
                return reinterpret_cast<LRESULT>(g_inputBrush);
            }
            if (id == IDC_STATIC_STATUS) {
                SetTextColor(dc, g_statusColor);
            } else if (id == IDC_STATIC_IMPORT) {
                SetTextColor(dc, g_importColor);
            } else if (id == IDC_STATIC_APPEARANCE || id == IDC_STATIC_SHAPE ||
                       id == IDC_STATIC_MONITOR || id == IDC_STATIC_PROCESS) {
                SetTextColor(dc, kColorAccent);
            } else if (id == IDC_STATIC_PREVIEW_HINT || id == IDC_STATIC_INFO ||
                       (id >= IDC_SLIDER_VALUE_BASE && id < IDC_SLIDER_VALUE_BASE + kSliderCount)) {
                SetTextColor(dc, kColorMuted);
            } else {
                SetTextColor(dc, kColorText);
            }
            if (id == IDC_STATIC_STATUS || id == IDC_STATIC_PREVIEW_HINT) {
                return reinterpret_cast<LRESULT>(g_backgroundBrush);
            }
            return reinterpret_cast<LRESULT>(g_panelBrush);
        }

        case WM_CTLCOLOREDIT:
        case WM_CTLCOLORLISTBOX: {
            HDC dc = reinterpret_cast<HDC>(wParam);
            SetTextColor(dc, kColorText);
            SetBkColor(dc, kColorInput);
            return reinterpret_cast<LRESULT>(g_inputBrush);
        }

        case WM_CTLCOLORBTN:
            return reinterpret_cast<LRESULT>(g_panelBrush);

        case WM_MEASUREITEM: {
            auto* measure = reinterpret_cast<MEASUREITEMSTRUCT*>(lParam);
            if (measure->CtlType == ODT_COMBOBOX) {
                measure->itemHeight = UINT(Scale(24));
                return TRUE;
            }
            break;
        }

        case WM_DRAWITEM: {
            const auto* draw = reinterpret_cast<const DRAWITEMSTRUCT*>(lParam);
            if (draw->CtlType == ODT_COMBOBOX) {
                DrawComboItem(draw);
                return TRUE;
            }
            switch (draw->CtlID) {
                case IDC_BTN_COLOR:
                    DrawColorButton(draw, g_config.color, L"Colore principale");
                    return TRUE;
                case IDC_BTN_OUTLINE_COLOR:
                    DrawColorButton(draw, g_config.outlineColor, L"Colore contorno");
                    return TRUE;
                case IDC_TAB_CROSSHAIR:
                    DrawTabButton(draw, g_tabIndex == 0);
                    return TRUE;
                case IDC_TAB_OVERLAY:
                    DrawTabButton(draw, g_tabIndex == 1);
                    return TRUE;
                case IDC_RADIO_CODE:
                    DrawChoiceButton(draw, g_config.source == mirino::kSourceCode);
                    return TRUE;
                case IDC_RADIO_IMAGE:
                    DrawChoiceButton(draw, g_config.source == mirino::kSourceImage);
                    return TRUE;
                case IDC_RADIO_EXTERNAL:
                    DrawChoiceButton(draw, g_config.overlayMode == mirino::kOverlayExternal);
                    return TRUE;
                case IDC_RADIO_INJECTED:
                    DrawChoiceButton(draw, g_config.overlayMode == mirino::kOverlayInjected);
                    return TRUE;
                case IDC_CHK_TSTYLE:
                    DrawCheckButton(draw, g_config.tStyle != 0);
                    return TRUE;
                case IDC_CHK_OUTER:
                    DrawCheckButton(draw, g_config.outer.enabled != 0);
                    return TRUE;
                case IDC_CHK_RESSCALE:
                    DrawCheckButton(draw, g_config.resolutionMode == mirino::kScaleWithHeight);
                    return TRUE;
                default:
                    DrawActionButton(draw);
                    return TRUE;
            }
        }

        case WM_HSCROLL: {
            HWND slider = reinterpret_cast<HWND>(lParam);
            if (!slider) {
                break;
            }
            const int id = GetDlgCtrlID(slider);
            if (id >= IDC_SLIDER_BASE && id < IDC_SLIDER_BASE + kSliderCount) {
                const int index = id - IDC_SLIDER_BASE;
                const int raw = int(SendMessageW(slider, kSliderGet, 0, 0));
                ApplySliderToConfig(index, raw);
                SetWindowTextW(GetDlgItem(hwnd, IDC_SLIDER_VALUE_BASE + index),
                               FormatSlider(index, raw).c_str());
                ConfigChanged();
            }
            return 0;
        }

        case WM_TIMER:
            if (wParam == kTopmostTimer) {
                g_overlay.ReassertTopmost();
            }
            return 0;

        case kTrayCallback:
            if (LOWORD(lParam) == WM_LBUTTONUP || LOWORD(lParam) == WM_LBUTTONDBLCLK) {
                ShowMainWindow(hwnd);
            } else if (LOWORD(lParam) == WM_RBUTTONUP || LOWORD(lParam) == WM_CONTEXTMENU) {
                ShowTrayMenu(hwnd);
            }
            return 0;

        case kShowWindowMessage:
            ShowMainWindow(hwnd);
            return 0;

        case WM_COMMAND: {
            const int id = LOWORD(wParam);
            const int notification = HIWORD(wParam);
            switch (id) {
                case IDC_TAB_CROSSHAIR:
                case IDC_TAB_OVERLAY:
                    if (notification == BN_CLICKED) {
                        g_tabIndex = id == IDC_TAB_CROSSHAIR ? 0 : 1;
                        RefreshVisibility();
                        InvalidateRect(hwnd, nullptr, TRUE);
                    }
                    break;

                case IDC_RADIO_CODE:
                case IDC_RADIO_IMAGE:
                    if (notification == BN_CLICKED) {
                        g_config.source = id == IDC_RADIO_CODE ? mirino::kSourceCode
                                                               : mirino::kSourceImage;
                        if (g_config.source == mirino::kSourceImage) {
                            EnsureImageLoaded();
                        }
                        RefreshVisibility();
                        InvalidateRect(GetDlgItem(hwnd, IDC_RADIO_CODE), nullptr, TRUE);
                        InvalidateRect(GetDlgItem(hwnd, IDC_RADIO_IMAGE), nullptr, TRUE);
                        ConfigChanged();
                        SaveSettings();
                    }
                    break;

                case IDC_BTN_IMPORT:
                    ImportCodeFromEdit();
                    break;

                case IDC_BTN_BROWSE:
                    BrowseImage();
                    break;

                case IDC_BTN_COLOR:
                    PickColor(false);
                    break;

                case IDC_BTN_OUTLINE_COLOR:
                    PickColor(true);
                    break;

                case IDC_CHK_TSTYLE:
                    if (notification == BN_CLICKED) {
                        g_config.tStyle = g_config.tStyle ? 0 : 1;
                        InvalidateRect(reinterpret_cast<HWND>(lParam), nullptr, TRUE);
                        ConfigChanged();
                        SaveSettings();
                    }
                    break;

                case IDC_CHK_OUTER:
                    if (notification == BN_CLICKED) {
                        g_config.outer.enabled = g_config.outer.enabled ? 0 : 1;
                        InvalidateRect(reinterpret_cast<HWND>(lParam), nullptr, TRUE);
                        ConfigChanged();
                        SaveSettings();
                    }
                    break;

                case IDC_CHK_RESSCALE:
                    if (notification == BN_CLICKED) {
                        g_config.resolutionMode = g_config.resolutionMode == mirino::kScaleWithHeight
                                                      ? mirino::kAbsolutePixels
                                                      : mirino::kScaleWithHeight;
                        InvalidateRect(reinterpret_cast<HWND>(lParam), nullptr, TRUE);
                        ConfigChanged();
                        SaveSettings();
                    }
                    break;

                case IDC_COMBO_SHAPE:
                    if (notification == CBN_SELCHANGE) {
                        const LRESULT selection = SendMessageW(reinterpret_cast<HWND>(lParam), CB_GETCURSEL, 0, 0);
                        if (selection >= 0) {
                            g_config.shape = int(selection);
                            ConfigChanged();
                        }
                    }
                    break;

                case IDC_BTN_RESET:
                    ResetAppearance();
                    break;

                case IDC_RADIO_EXTERNAL:
                case IDC_RADIO_INJECTED:
                    if (notification == BN_CLICKED) {
                        g_config.overlayMode = id == IDC_RADIO_EXTERNAL ? mirino::kOverlayExternal
                                                                        : mirino::kOverlayInjected;
                        InvalidateRect(GetDlgItem(hwnd, IDC_RADIO_EXTERNAL), nullptr, TRUE);
                        InvalidateRect(GetDlgItem(hwnd, IDC_RADIO_INJECTED), nullptr, TRUE);
                        UpdateOverlay();
                        SaveSettings();
                        if (g_config.overlayMode == mirino::kOverlayInjected) {
                            std::wstring antiCheat;
                            if (mirino::FindRunningAntiCheat(&antiCheat)) {
                                SetStatus(L"Anti-cheat rilevato (" + antiCheat +
                                              L"): l'iniezione è bloccata. Usa l'overlay esterno.",
                                          kColorError);
                            } else {
                                SetStatus(L"Modalità iniettata: può essere rilevata dagli anti-cheat.",
                                          kColorMuted);
                            }
                        } else {
                            SetStatus(L"Overlay esterno: non inietta nulla nel gioco.", kColorMuted);
                        }
                    }
                    break;

                case IDC_COMBO_MONITOR:
                    if (notification == CBN_SELCHANGE) {
                        const LRESULT selection = SendMessageW(reinterpret_cast<HWND>(lParam), CB_GETCURSEL, 0, 0);
                        if (selection >= 0) {
                            g_config.monitorIndex = int(selection);
                            UpdateOverlay();
                            SaveSettings();
                        }
                    }
                    break;

                case IDC_BTN_REFRESH_MONITORS:
                    RefreshMonitors();
                    ApplyConfigToControls(false);
                    UpdateOverlay();
                    SetStatus(L"Monitor aggiornati.", kColorMuted);
                    break;

                case IDC_BTN_REFRESH_PROCESSES:
                    RefreshProcesses();
                    SetStatus(L"Elenco processi aggiornato (" + std::to_wstring(g_processes.size()) +
                                  L" finestre).",
                              kColorMuted);
                    break;

                case IDC_BTN_INJECT:
                    InjectIntoSelectedProcess();
                    break;

                case IDC_BTN_LAUNCH:
                    LaunchAndInjectFromDialog();
                    break;

                case IDC_BTN_TOGGLE:
                    ToggleOverlay();
                    break;

                default:
                    break;
            }
            return 0;
        }

        case WM_DISPLAYCHANGE:
            RefreshMonitors();
            UpdateOverlay();
            return 0;

        case WM_CLOSE:
            if (!g_exiting) {
                SaveSettings();
                ShowWindow(hwnd, SW_HIDE);
                if (!g_closeHintShown) {
                    ShowTrayBalloon();
                    g_closeHintShown = true;
                }
                return 0;
            }
            g_overlay.Hide();
            if (g_shared) {
                mirino::PublishConfig(g_shared, g_config, false);
            }
            SaveSettings();
            KillTimer(hwnd, kTopmostTimer);
            RemoveTrayIcon();
            DestroyWindow(hwnd);
            return 0;

        case WM_ENDSESSION:
            if (wParam) {
                g_exiting = true;
                SaveSettings();
            }
            return 0;

        case WM_DESTROY:
            RemoveTrayIcon();
            PostQuitMessage(0);
            return 0;

        default:
            if (message == g_taskbarCreated) {
                g_trayAdded = false;
                AddTrayIcon(hwnd);
                return 0;
            }
            break;
    }
    return DefWindowProcW(hwnd, message, wParam, lParam);
}

}  // namespace

int APIENTRY wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int showCommand) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    EnableDarkApplicationMode();

    INITCOMMONCONTROLSEX controls{};
    controls.dwSize = sizeof(controls);
    controls.dwICC = ICC_STANDARD_CLASSES | ICC_BAR_CLASSES;
    InitCommonControlsEx(&controls);

    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    g_instance = instance;
    g_myPid = GetCurrentProcessId();

    g_instanceMutex = CreateMutexW(nullptr, TRUE, L"Local\\ReCrosshair_App_v1");
    if (g_instanceMutex && GetLastError() == ERROR_ALREADY_EXISTS) {
        if (HWND existing = FindWindowW(L"ReCrosshairMainWindow", nullptr)) {
            PostMessageW(existing, kShowWindowMessage, 0, 0);
        } else {
            MessageBoxW(nullptr, L"ReCrosshair è già in esecuzione nella tray.", L"ReCrosshair",
                        MB_OK | MB_ICONINFORMATION);
        }
        return 0;
    }

    InitSettingsPath();
    LoadSettings();
    CreateSharedState();

    g_appIcon = LoadIconW(instance, MAKEINTRESOURCEW(IDI_APPICON));
    if (!g_appIcon) {
        g_appIcon = LoadIconW(nullptr, IDI_APPLICATION);
    }

    WNDCLASSEXW windowClass{};
    windowClass.cbSize = sizeof(windowClass);
    windowClass.style = CS_HREDRAW | CS_VREDRAW;
    windowClass.lpfnWndProc = MainWndProc;
    windowClass.hInstance = instance;
    windowClass.hIcon = g_appIcon;
    windowClass.hIconSm = g_appIcon;
    windowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    windowClass.hbrBackground = nullptr;
    windowClass.lpszClassName = L"ReCrosshairMainWindow";
    if (!RegisterClassExW(&windowClass)) {
        return 1;
    }

    const int systemDpi = int(GetDpiForSystem());
    const int width = MulDiv(kClientWidth, systemDpi > 0 ? systemDpi : 96, 96);
    const int height = MulDiv(kClientHeight, systemDpi > 0 ? systemDpi : 96, 96);
    RECT rect{0, 0, width, height};
    const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN;
    AdjustWindowRectEx(&rect, style, FALSE, 0);

    HWND hwnd = CreateWindowExW(0, windowClass.lpszClassName, L"ReCrosshair — Overlay Crosshair",
                                style, CW_USEDEFAULT, CW_USEDEFAULT, rect.right - rect.left,
                                rect.bottom - rect.top, nullptr, nullptr, instance, nullptr);
    if (!hwnd) {
        return 1;
    }

    CenterMainWindow(hwnd);
    ShowWindow(hwnd, showCommand == 0 ? SW_SHOWNORMAL : showCommand);
    UpdateWindow(hwnd);

    MSG message{};
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        if (!IsDialogMessageW(hwnd, &message)) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
    }

    RemoveTrayIcon();
    if (g_shared) {
        UnmapViewOfFile(g_shared);
        g_shared = nullptr;
    }
    if (g_sharedMapping) {
        CloseHandle(g_sharedMapping);
        g_sharedMapping = nullptr;
    }
    if (g_instanceMutex) {
        CloseHandle(g_instanceMutex);
        g_instanceMutex = nullptr;
    }
    if (g_fonts.ui) DeleteObject(g_fonts.ui);
    if (g_fonts.bold) DeleteObject(g_fonts.bold);
    if (g_fonts.smallFont) DeleteObject(g_fonts.smallFont);
    if (g_fonts.brand) DeleteObject(g_fonts.brand);
    if (g_backgroundBrush) DeleteObject(g_backgroundBrush);
    if (g_panelBrush) DeleteObject(g_panelBrush);
    if (g_surfaceBrush) DeleteObject(g_surfaceBrush);
    if (g_inputBrush) DeleteObject(g_inputBrush);
    if (g_accentBrush) DeleteObject(g_accentBrush);
    if (g_trackBrush) DeleteObject(g_trackBrush);
    if (g_previewBrush) DeleteObject(g_previewBrush);
    if (g_borderPen) DeleteObject(g_borderPen);
    if (g_accentPen) DeleteObject(g_accentPen);
    if (g_gridPen) DeleteObject(g_gridPen);
    if (g_centerPen) DeleteObject(g_centerPen);
    CoUninitialize();
    return 0;
}
