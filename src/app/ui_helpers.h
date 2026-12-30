#pragma once

#include "app/ui_widgets.h"
#include "common/config.h"
#include "common/raster.h"

#include <QColor>
#include <QFont>
#include <QIcon>
#include <QImage>
#include <QLabel>
#include <QString>

#include <string>
#include <vector>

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
    const char* label;
    int minRaw;
    int maxRaw;
};

inline constexpr SliderSpec kSliders[] = {
    {"Length", 0, 600},        {"Thickness", 5, 200},     {"Gap", -100, 400},
    {"Dot", 0, 200},            {"Outline", 0, 60},        {"Opacity", 0, 100},
    {"Offset X", -2000, 2000}, {"Offset Y", -2000, 2000}, {"Scale", 25, 300},
};

QImage ToQImage(const mirino::Bitmap& bitmap);
QIcon AppIcon();
QString FormatSlider(int index, int raw);
QLabel* Label(const QString& text, const QColor& color = ui::kInk, int pointSize = 0,
              QFont::Weight weight = QFont::Normal);
QLabel* SectionLabel(const QString& text);

// %APPDATA%\ReCrosshair e %APPDATA%\ReCrosshair\images
QString AppDataDirectory();
QString SettingsPath();
QString ImagesDirectory();

std::wstring FileNameOf(const std::wstring& path);
std::wstring HookDllPath();

std::vector<MonitorInfo> EnumerateMonitors();
std::vector<ProcessInfo> EnumerateProcesses();
