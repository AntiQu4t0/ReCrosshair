// ReCrosshair: helper condivisi dell'interfaccia e avvio dell'app.

#include "app/main_window.h"
#include "app/ui_helpers.h"
#include "app/ui_theme.h"
#include "app/ui_widgets.h"
#include "common/config.h"
#include "resource.h"
#include "version.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <windows.h>
#include <dwmapi.h>
#include <shlobj.h>

#include <QApplication>
#include <QFileInfo>
#include <QFont>
#include <QIcon>
#include <QImage>
#include <QPalette>
#include <QPixmap>
#include <QString>
#include <QTimer>

#include <algorithm>
#include <cmath>

namespace {

QString KnownFolderPath(KNOWNFOLDERID id) {
    PWSTR raw = nullptr;
    QString result;
    if (SUCCEEDED(SHGetKnownFolderPath(id, KF_FLAG_CREATE, nullptr, &raw)) && raw) {
        result = QString::fromWCharArray(raw);
    }
    if (raw) {
        CoTaskMemFree(raw);
    }
    return result;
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
    if (FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData, KF_FLAG_CREATE, nullptr,
                                    &localAppData))) {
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

struct ProcessCollector {
    std::vector<DWORD> seen;
    std::vector<ProcessInfo> items;
    DWORD self = 0;
};

BOOL CALLBACK MonitorProc(HMONITOR monitor, HDC, LPRECT, LPARAM context) {
    auto* list = reinterpret_cast<std::vector<MonitorInfo>*>(context);
    MONITORINFOEXW info{};
    info.cbSize = sizeof(info);
    if (GetMonitorInfoW(monitor, &info)) {
        MonitorInfo entry;
        entry.rect = info.rcMonitor;
        entry.device = info.szDevice;
        entry.primary = (info.dwFlags & MONITORINFOF_PRIMARY) != 0;
        list->push_back(entry);
    }
    return TRUE;
}

BOOL CALLBACK ProcessProc(HWND window, LPARAM context) {
    auto* collector = reinterpret_cast<ProcessCollector*>(context);
    if (!IsWindowVisible(window)) {
        return TRUE;
    }
    if (GetWindowLongPtrW(window, GWL_EXSTYLE) & WS_EX_TOOLWINDOW) {
        return TRUE;
    }
    if (GetWindowTextLengthW(window) == 0) {
        return TRUE;
    }
    DWORD cloaked = 0;
    if (SUCCEEDED(DwmGetWindowAttribute(window, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) &&
        cloaked) {
        return TRUE;
    }
    DWORD pid = 0;
    GetWindowThreadProcessId(window, &pid);
    if (pid == 0 || pid == collector->self) {
        return TRUE;
    }
    if (std::find(collector->seen.begin(), collector->seen.end(), pid) !=
        collector->seen.end()) {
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

    collector->seen.push_back(pid);
    collector->items.push_back(ProcessInfo{pid, name, titleText});
    return TRUE;
}

}  // namespace

// ---------------------------------------------------------------------------
// Helper condivisi
// ---------------------------------------------------------------------------

QImage ToQImage(const mirino::Bitmap& bitmap) {
    if (bitmap.Empty()) {
        return {};
    }
    const QImage view(reinterpret_cast<const uchar*>(bitmap.pixels.data()), bitmap.width,
                      bitmap.height, bitmap.width * 4, QImage::Format_ARGB32_Premultiplied);
    return view.copy();
}

QIcon AppIcon() {
    HICON icon = static_cast<HICON>(
        LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDI_APPICON), IMAGE_ICON, 64, 64,
                   LR_DEFAULTSIZE));
    if (!icon) {
        return {};
    }
    const QImage image = QImage::fromHICON(icon);
    DestroyIcon(icon);
    return QIcon(QPixmap::fromImage(image));
}

QString FormatSlider(int index, int raw) {
    if (index == SL_OPACITY) {
        return QStringLiteral("%1%").arg(raw);
    }
    return QStringLiteral("%1 px").arg(raw / 10.0, 0, 'f', 1);
}

QLabel* Label(const QString& text, const QColor& color, int pointSize, QFont::Weight weight) {
    auto* label = new QLabel(text);
    QFont f = label->font();
    if (pointSize > 0) {
        f.setPointSize(pointSize);
    }
    f.setWeight(weight);
    label->setFont(f);
    label->setStyleSheet(QStringLiteral("color: %1; background: transparent;").arg(color.name()));
    return label;
}

QLabel* SectionLabel(const QString& text) {
    auto* label = Label(text, ui::kInk, 0, QFont::DemiBold);
    QFont f = label->font();
    f.setPointSizeF(std::max(7.0, f.pointSizeF() - 0.2));
    label->setFont(f);
    return label;
}

QString AppDataDirectory() {
    const QString base = KnownFolderPath(FOLDERID_RoamingAppData);
    if (base.isEmpty()) {
        return {};
    }
    const QString directory = base + QStringLiteral("\\ReCrosshair");
    CreateDirectoryW(directory.toStdWString().c_str(), nullptr);
    return directory;
}

QString SettingsPath() {
    const QString directory = AppDataDirectory();
    return directory.isEmpty() ? QString() : directory + QStringLiteral("\\settings.ini");
}

QString ImagesDirectory() {
    const QString directory = AppDataDirectory();
    if (directory.isEmpty()) {
        return {};
    }
    const QString images = directory + QStringLiteral("\\images");
    CreateDirectoryW(images.toStdWString().c_str(), nullptr);
    return images;
}

std::wstring FileNameOf(const std::wstring& path) {
    const size_t slash = path.find_last_of(L"\\/");
    return slash == std::wstring::npos ? path : path.substr(slash + 1);
}

std::wstring HookDllPath() {
    const std::wstring local = ExeDirectory() + L"\\ReCrosshairHook.dll";
    if (GetFileAttributesW(local.c_str()) != INVALID_FILE_ATTRIBUTES) {
        return local;
    }
    static const std::wstring extracted = ExtractEmbeddedHook();
    return extracted;
}

std::vector<MonitorInfo> EnumerateMonitors() {
    std::vector<MonitorInfo> monitors;
    EnumDisplayMonitors(nullptr, nullptr, MonitorProc, reinterpret_cast<LPARAM>(&monitors));
    return monitors;
}

std::vector<ProcessInfo> EnumerateProcesses() {
    ProcessCollector collector;
    collector.self = GetCurrentProcessId();
    EnumWindows(ProcessProc, reinterpret_cast<LPARAM>(&collector));
    std::sort(collector.items.begin(), collector.items.end(),
              [](const ProcessInfo& a, const ProcessInfo& b) {
                  return wcscmp(a.name.c_str(), b.name.c_str()) < 0;
              });
    return collector.items;
}

// ---------------------------------------------------------------------------
// Avvio
// ---------------------------------------------------------------------------

int main(int argc, char** argv) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    QApplication app(argc, argv);
    app.setQuitOnLastWindowClosed(false);
    app.setStyle(QStringLiteral("Fusion"));
    app.setApplicationName(QStringLiteral("ReCrosshair"));
    app.setApplicationVersion(QStringLiteral(RECROSSHAIR_VERSION_A));
    app.setWindowIcon(AppIcon());

    QFont font(QStringLiteral("Segoe UI"), 10);
    app.setFont(font);

    QPalette palette;
    palette.setColor(QPalette::Window, ui::kSurface);
    palette.setColor(QPalette::WindowText, ui::kInk);
    palette.setColor(QPalette::Base, ui::kSurface);
    palette.setColor(QPalette::AlternateBase, ui::kRaised);
    palette.setColor(QPalette::Text, ui::kInk);
    palette.setColor(QPalette::Button, ui::kRaised);
    palette.setColor(QPalette::ButtonText, ui::kInk);
    palette.setColor(QPalette::Highlight, ui::kInk);
    palette.setColor(QPalette::HighlightedText, ui::kOnAccent);
    palette.setColor(QPalette::ToolTipBase, ui::kRaised);
    palette.setColor(QPalette::ToolTipText, ui::kInk);
    palette.setColor(QPalette::PlaceholderText, ui::kFaint);
    palette.setColor(QPalette::Light, QColor(70, 70, 76));
    palette.setColor(QPalette::Midlight, QColor(50, 50, 55));
    palette.setColor(QPalette::Mid, QColor(36, 36, 40));
    palette.setColor(QPalette::Dark, QColor(18, 18, 20));
    palette.setColor(QPalette::Shadow, QColor(0, 0, 0));
    palette.setColor(QPalette::Disabled, QPalette::Text, ui::kFaint);
    palette.setColor(QPalette::Disabled, QPalette::ButtonText, ui::kFaint);
    palette.setColor(QPalette::Disabled, QPalette::WindowText, ui::kFaint);
    app.setPalette(palette);

    HANDLE mutex = CreateMutexW(nullptr, TRUE, L"Local\\ReCrosshair_App_v1");
    if (mutex && GetLastError() == ERROR_ALREADY_EXISTS) {
        MessageBoxW(nullptr, L"ReCrosshair is already running in the tray.", L"ReCrosshair",
                    MB_OK | MB_ICONINFORMATION);
        return 0;
    }

    QString screenshot;
    const QStringList arguments = app.arguments();
    const int shotIndex = arguments.indexOf(QStringLiteral("--screenshot"));
    if (shotIndex >= 0 && shotIndex + 1 < arguments.size()) {
        screenshot = arguments[shotIndex + 1];
    }

    MainWindow window(!screenshot.isEmpty());
    if (!screenshot.isEmpty()) {
        // Rende la finestra per una cattura senza mostrarla sullo schermo.
        window.setAttribute(Qt::WA_DontShowOnScreen, true);
    }
    const int tabIndex = arguments.indexOf(QStringLiteral("--tab"));
    if (tabIndex >= 0 && tabIndex + 1 < arguments.size()) {
        window.selectTab(arguments[tabIndex + 1].toInt());
    }
    const int modeIndex = arguments.indexOf(QStringLiteral("--mode"));
    if (modeIndex >= 0 && modeIndex + 1 < arguments.size()) {
        window.selectMode(arguments[modeIndex + 1].toInt());
    }

    window.show();
    if (!screenshot.isEmpty()) {
        QTimer::singleShot(700, &app, [&window, screenshot] {
            window.grab().save(screenshot);
            QApplication::quit();
        });
    } else {
        window.startAutoUpdateCheck();
    }

    const int result = app.exec();
    if (mutex) {
        ReleaseMutex(mutex);
        CloseHandle(mutex);
    }
    CoUninitialize();
    return result;
}
