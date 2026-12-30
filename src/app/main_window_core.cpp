// Logica della finestra principale: stato, anteprima, overlay, iniezione,
// aggiornamenti automatici e tray.

#include "app/main_window.h"
#include "app/injector.h"
#include "app/ui_helpers.h"
#include "app/ui_theme.h"
#include "app/ui_widgets.h"
#include "common/codes.h"
#include "version.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>

#include <QAction>
#include <QApplication>
#include <QCloseEvent>
#include <QColorDialog>
#include <QComboBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QSignalBlocker>
#include <QSystemTrayIcon>

#include <algorithm>
#include <cmath>
#include <thread>

using namespace ui;

// ---------------------------------------------------------------------------
// Stato
// ---------------------------------------------------------------------------

void MainWindow::SetStatus(const QString& text, const QColor& color) {
    if (!m_statusLabel) {
        return;
    }
    m_statusLabel->setText(text);
    m_statusLabel->setStyleSheet(
        QStringLiteral("color: %1; background: transparent;").arg(color.name()));
    if (m_statusDot) {
        m_statusDot->setColor(color, m_active);
    }
}

void MainWindow::SetImportStatus(const QString& text, const QColor& color) {
    if (!m_importLabel) {
        return;
    }
    m_importLabel->setText(text);
    m_importLabel->setStyleSheet(
        QStringLiteral("color: %1; background: transparent;").arg(color.name()));
}

// ---------------------------------------------------------------------------
// Configurazione e anteprima
// ---------------------------------------------------------------------------

int MainWindow::SliderRawFromConfig(int index) const {
    float value = 0.0f;
    switch (index) {
        case SL_LENGTH: value = m_config.inner.length * 10.0f; break;
        case SL_THICKNESS: value = m_config.inner.thickness * 10.0f; break;
        case SL_GAP: value = m_config.inner.gap * 10.0f; break;
        case SL_DOT: value = m_config.dotSize * 10.0f; break;
        case SL_OUTLINE: value = m_config.outlineSize * 10.0f; break;
        case SL_OPACITY: value = m_config.inner.opacity * 100.0f; break;
        case SL_OFFSET_X: value = m_config.offsetX * 10.0f; break;
        case SL_OFFSET_Y: value = m_config.offsetY * 10.0f; break;
        case SL_SCALE: value = m_config.scale * 100.0f; break;
        default: break;
    }
    return std::clamp(int(std::lround(value)), kSliders[index].minRaw, kSliders[index].maxRaw);
}

void MainWindow::ApplySliderToConfig(int index, int raw) {
    const float units = float(raw);
    switch (index) {
        case SL_LENGTH: m_config.inner.length = units / 10.0f; break;
        case SL_THICKNESS: m_config.inner.thickness = units / 10.0f; break;
        case SL_GAP: m_config.inner.gap = units / 10.0f; break;
        case SL_DOT:
            m_config.dotSize = units / 10.0f;
            m_config.dotEnabled = raw > 0 ? 1 : 0;
            break;
        case SL_OUTLINE:
            m_config.outlineSize = units / 10.0f;
            m_config.outline = raw > 0 ? 1 : 0;
            break;
        case SL_OPACITY: m_config.inner.opacity = units / 100.0f; break;
        case SL_OFFSET_X: m_config.offsetX = units / 10.0f; break;
        case SL_OFFSET_Y: m_config.offsetY = units / 10.0f; break;
        case SL_SCALE: m_config.scale = units / 100.0f; break;
        default: break;
    }
}

void MainWindow::EnsureImageLoaded() {
    const std::wstring path = mirino::GetImagePath(m_config);
    FILETIME writeTime{};
    bool exists = false;
    WIN32_FILE_ATTRIBUTE_DATA attributes{};
    if (!path.empty() && GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &attributes)) {
        writeTime = attributes.ftLastWriteTime;
        exists = true;
    }
    const QString pathText = QString::fromStdWString(path);
    const bool changed =
        pathText != m_imagePathLoaded || CompareFileTime(&writeTime, &m_imageTime) != 0;
    if (changed) {
        m_imageCache = exists ? mirino::LoadImageFile(path) : mirino::Bitmap{};
        m_imagePathLoaded = pathText;
        m_imageTime = writeTime;
    }
}

void MainWindow::RefreshPreview() {
    // Il mirino si disegna alla stessa altezza del monitor scelto: a 1:1
    // l'anteprima ha la stessa dimensione dell'overlay.
    int targetHeight = 1080;
    QString reference = QStringLiteral("1080p");
    if (!m_monitors.empty()) {
        const int index = std::clamp(m_config.monitorIndex, 0, int(m_monitors.size()) - 1);
        const MonitorInfo& monitor = m_monitors[size_t(index)];
        targetHeight = monitor.rect.bottom - monitor.rect.top;
        reference = QStringLiteral("%1×%2")
                        .arg(monitor.rect.right - monitor.rect.left)
                        .arg(targetHeight);
    }

    mirino::Bitmap bitmap;
    if (m_config.source == mirino::kSourceImage) {
        EnsureImageLoaded();
        bitmap = mirino::RenderImageOverlay(m_imageCache, m_config, targetHeight);
    } else {
        bitmap = mirino::RenderOverlay(m_config, targetHeight);
    }
    if (m_preview) {
        m_preview->setImage(ToQImage(bitmap));
        m_preview->setReference(reference);

        QString description;
        if (m_config.source == mirino::kSourceImage) {
            description = bitmap.Empty()
                              ? QStringLiteral("Image: invalid file")
                              : QStringLiteral("Image: ") +
                                    QString::fromStdWString(
                                        FileNameOf(mirino::GetImagePath(m_config)));
        } else if (m_config.resolutionMode == mirino::kAbsolutePixels) {
            description = QStringLiteral("Absolute pixels (like VALORANT)");
        } else {
            description = QStringLiteral("Scales with resolution (like CS2)");
        }
        m_preview->setDescription(description);
        m_preview->setEmptyText(m_config.source == mirino::kSourceImage
                                    ? QStringLiteral("Image not loaded")
                                    : QStringLiteral("No active lines"));
    }
}

void MainWindow::PublishShared() {
    if (!m_shared) {
        return;
    }
    const bool injected =
        m_active && m_injected && m_config.overlayMode == mirino::kOverlayInjected;
    mirino::PublishConfig(m_shared, m_config, injected);
}

void MainWindow::UpdateOverlay() {
    PublishShared();
    if (!m_active || m_config.overlayMode == mirino::kOverlayInjected) {
        m_overlay.Hide();
        return;
    }
    if (m_monitors.empty()) {
        m_overlay.Hide();
        return;
    }
    const int index = std::clamp(m_config.monitorIndex, 0, int(m_monitors.size()) - 1);
    const MonitorInfo& monitor = m_monitors[size_t(index)];

    mirino::Bitmap bitmap;
    if (m_config.source == mirino::kSourceImage) {
        EnsureImageLoaded();
        bitmap =
            mirino::RenderImageOverlay(m_imageCache, m_config, monitor.rect.bottom - monitor.rect.top);
    } else {
        bitmap = mirino::RenderOverlay(m_config, monitor.rect.bottom - monitor.rect.top);
    }
    if (bitmap.Empty()) {
        m_overlay.Hide();
        return;
    }

    const int height = monitor.rect.bottom - monitor.rect.top;
    const int width = monitor.rect.right - monitor.rect.left;
    const float factor = float(height) / 1080.0f;
    const int centerX =
        monitor.rect.left + width / 2 + int(std::lround(m_config.offsetX * factor));
    const int centerY =
        monitor.rect.top + height / 2 + int(std::lround(m_config.offsetY * factor));
    m_overlay.Update(reinterpret_cast<HWND>(winId()), bitmap, centerX - bitmap.width / 2,
                     centerY - bitmap.height / 2);
}

void MainWindow::ConfigChanged() {
    RefreshPreview();
    if (m_active) {
        UpdateOverlay();
    } else {
        PublishShared();
    }
    ScheduleSave();
}

void MainWindow::ToggleOverlay() {
    if (!m_active && m_config.overlayMode == mirino::kOverlayInjected && !m_injected) {
        SetStatus(QStringLiteral("Injected mode: inject into a process first."), kError);
        ApplyOverlayStateUi();
        return;
    }
    m_active = !m_active;
    ApplyOverlayStateUi();
    UpdateOverlay();
    if (m_active) {
        if (m_config.overlayMode == mirino::kOverlayInjected) {
            SetStatus(QStringLiteral("Overlay active (injected)."), kInk);
        } else {
            SetStatus(QStringLiteral("Overlay active (external window)."), kInk);
        }
    } else {
        SetStatus(QStringLiteral("Overlay off."), kMuted);
    }
}

// ---------------------------------------------------------------------------
// Comandi
// ---------------------------------------------------------------------------

void MainWindow::ImportCode() {
    const QString text = m_codeEdit ? m_codeEdit->text().trimmed() : QString();
    if (text.isEmpty()) {
        SetImportStatus(QStringLiteral("Paste a crosshair code first."), kError);
        return;
    }
    const std::string utf8 = text.toStdString();
    const mirino::ImportResult result = mirino::ImportCrosshairCode(utf8, m_config);
    if (!result.ok) {
        SetImportStatus(QStringLiteral("Import failed: %1")
                            .arg(QString::fromStdWString(result.detail)),
                        kError);
        return;
    }
    m_config = result.config;
    m_codeText = text;
    ApplyConfigToControls();
    RefreshPreview();
    UpdateOverlay();
    SetImportStatus(QStringLiteral("%1 imported. %2")
                        .arg(QString::fromStdWString(result.source),
                             QString::fromStdWString(result.detail)),
                    kInk);
    SetStatus(QStringLiteral("Code imported from %1.")
                  .arg(QString::fromStdWString(result.source)),
              kInk);
    SaveSettings();
}

void MainWindow::PickColor(bool outline) {
    const uint32_t current = outline ? m_config.outlineColor : m_config.color;
    const QColor initial(mirino::ColorR(current), mirino::ColorG(current),
                         mirino::ColorB(current));
    const QColor chosen = QColorDialog::getColor(
        initial, this,
        outline ? QStringLiteral("Outline color") : QStringLiteral("Main color"));
    if (!chosen.isValid()) {
        return;
    }
    const uint32_t color = mirino::MakeColor(uint8_t(chosen.red()), uint8_t(chosen.green()),
                                             uint8_t(chosen.blue()), mirino::ColorA(current));
    if (outline) {
        m_config.outlineColor = color;
    } else {
        m_config.color = color;
    }
    m_config.outline = m_config.outlineSize > 0.01f ? 1 : 0;
    ApplyConfigToControls();
    ConfigChanged();
}

void MainWindow::ResetAppearance() {
    mirino::CrosshairConfig defaults;
    mirino::DefaultConfig(&defaults);
    defaults.source = m_config.source;
    defaults.monitorIndex = m_config.monitorIndex;
    defaults.overlayMode = m_config.overlayMode;
    mirino::SetImagePath(&defaults, mirino::GetImagePath(m_config));
    m_config = defaults;
    m_codeText.clear();
    ApplyConfigToControls();
    RefreshPreview();
    UpdateOverlay();
    SetStatus(QStringLiteral("Crosshair reset to defaults."), kMuted);
    SaveSettings();
}

void MainWindow::RefreshMonitors() {
    m_monitors = EnumerateMonitors();
    if (!m_monitorCombo) {
        return;
    }
    const QSignalBlocker blocker(m_monitorCombo);
    m_monitorCombo->clear();
    for (size_t i = 0; i < m_monitors.size(); ++i) {
        const MonitorInfo& monitor = m_monitors[i];
        m_monitorCombo->addItem(QStringLiteral("%1: %2×%3%4")
                                    .arg(i + 1)
                                    .arg(monitor.rect.right - monitor.rect.left)
                                    .arg(monitor.rect.bottom - monitor.rect.top)
                                    .arg(monitor.primary ? QStringLiteral(" (primary)")
                                                         : QString()));
    }
    if (m_monitors.empty()) {
        m_config.monitorIndex = 0;
    } else {
        m_config.monitorIndex =
            std::clamp(m_config.monitorIndex, 0, int(m_monitors.size()) - 1);
    }
    m_monitorCombo->setCurrentIndex(m_config.monitorIndex);
}

void MainWindow::UpdateModeVisibility() {
    // Il processo e l'iniezione servono solo con l'overlay iniettato.
    const bool injected = m_config.overlayMode == mirino::kOverlayInjected;
    if (m_processRow) {
        m_processRow->setVisible(injected);
    }
    if (m_actionsRow) {
        m_actionsRow->setVisible(injected);
    }
}

void MainWindow::RefreshProcesses() {
    m_processes = EnumerateProcesses();
    if (!m_processCombo) {
        return;
    }
    const QSignalBlocker blocker(m_processCombo);
    m_processCombo->clear();
    for (const ProcessInfo& process : m_processes) {
        m_processCombo->addItem(QStringLiteral("%1 — %2 (PID %3)")
                                    .arg(QString::fromStdWString(process.name),
                                         QString::fromStdWString(process.title))
                                    .arg(process.pid),
                                qulonglong(process.pid));
    }
    if (!m_processes.empty()) {
        m_processCombo->setCurrentIndex(0);
    }
}

void MainWindow::InjectSelectedProcess() {
    if (!m_processCombo || m_processCombo->currentIndex() < 0) {
        SetStatus(QStringLiteral("Select a process from the list first."), kError);
        return;
    }
    const DWORD pid = DWORD(m_processCombo->currentData().toULongLong());

    std::wstring antiCheat;
    if (mirino::FindRunningAntiCheat(&antiCheat)) {
        SetStatus(QStringLiteral("Anti-cheat detected (%1): injection blocked. Use the external "
                                 "overlay.")
                      .arg(QString::fromStdWString(antiCheat)),
                  kError);
        return;
    }

    HANDLE query = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!query) {
        SetStatus(QStringLiteral("Cannot check the process (error %1). Injection blocked for "
                                 "safety.")
                      .arg(GetLastError()),
                  kError);
        return;
    }
    wchar_t imagePath[1024] = {};
    DWORD size = 1024;
    const bool named = QueryFullProcessImageNameW(query, 0, imagePath, &size) != FALSE;
    BOOL wow64 = FALSE;
    IsWow64Process(query, &wow64);
    CloseHandle(query);

    if (!named) {
        SetStatus(QStringLiteral("Cannot identify the process: injection blocked."), kError);
        return;
    }
    const std::wstring targetName = FileNameOf(imagePath);
    if (mirino::IsProtectedGameName(targetName)) {
        SetStatus(QStringLiteral("\"%1\" uses an anti-cheat: injection blocked. Use the external "
                                 "overlay.")
                      .arg(QString::fromStdWString(targetName)),
                  kError);
        return;
    }
    if (wow64) {
        SetStatus(QStringLiteral("The process is 32-bit: ReCrosshair only supports 64-bit "
                                 "games."),
                  kError);
        return;
    }

    const QString question =
        QStringLiteral("You are about to inject ReCrosshairHook.dll into \"%1\".\n\n"
                       "Injection can be detected by anti-cheat software and cause your "
                       "account to be suspended or banned. Use it only on games without "
                       "anti-cheat.\n\nContinue?")
            .arg(QString::fromStdWString(targetName));
    if (QMessageBox::question(this, QStringLiteral("ReCrosshair — confirm injection"), question,
                              QMessageBox::Yes | QMessageBox::No,
                              QMessageBox::No) != QMessageBox::Yes) {
        SetStatus(QStringLiteral("Injection cancelled."), kMuted);
        return;
    }

    HANDLE process = OpenProcess(PROCESS_CREATE_THREAD | PROCESS_QUERY_INFORMATION |
                                     PROCESS_VM_OPERATION | PROCESS_VM_WRITE | PROCESS_VM_READ,
                                 FALSE, pid);
    if (!process) {
        SetStatus(QStringLiteral("Access to the process denied (error %1). Run ReCrosshair as "
                                 "administrator or use the external overlay.")
                      .arg(GetLastError()),
                  kError);
        return;
    }
    std::wstring error;
    const bool injected = mirino::InjectDllIntoProcess(process, HookDllPath(), &error);
    CloseHandle(process);
    if (!injected) {
        SetStatus(QStringLiteral("Injection blocked: %1").arg(QString::fromStdWString(error)),
                  kError);
        return;
    }

    m_config.overlayMode = mirino::kOverlayInjected;
    m_injected = true;
    ApplyConfigToControls();
    m_active = true;
    ApplyOverlayStateUi();
    UpdateOverlay();
    SetStatus(QStringLiteral("DLL injected into PID %1. Overlay active.").arg(pid), kInk);
    SaveSettings();
}

void MainWindow::LaunchAndInject() {
    const QString file = QFileDialog::getOpenFileName(
        this, QStringLiteral("Choose the game to launch"), QString(),
        QStringLiteral("Executables (*.exe)"));
    if (file.isEmpty()) {
        return;
    }
    std::wstring antiCheat;
    if (mirino::FindRunningAntiCheat(&antiCheat)) {
        SetStatus(QStringLiteral("Anti-cheat detected (%1): injection blocked. Use the external "
                                 "overlay.")
                      .arg(QString::fromStdWString(antiCheat)),
                  kError);
        return;
    }
    const std::wstring targetName = FileNameOf(file.toStdWString());
    if (mirino::IsProtectedGameName(targetName)) {
        SetStatus(QStringLiteral("\"%1\" uses an anti-cheat: injection blocked. Use the external "
                                 "overlay.")
                      .arg(QString::fromStdWString(targetName)),
                  kError);
        return;
    }

    const QString question =
        QStringLiteral("You are about to launch \"%1\" and inject ReCrosshairHook.dll.\n\n"
                       "Injection can be detected by anti-cheat software and cause your "
                       "account to be suspended or banned. Use it only on games without "
                       "anti-cheat.\n\nContinue?")
            .arg(QString::fromStdWString(targetName));
    if (QMessageBox::question(this, QStringLiteral("ReCrosshair — confirm launch and injection"),
                              question, QMessageBox::Yes | QMessageBox::No,
                              QMessageBox::No) != QMessageBox::Yes) {
        SetStatus(QStringLiteral("Launch cancelled."), kMuted);
        return;
    }

    DWORD pid = 0;
    std::wstring error;
    if (!mirino::LaunchAndInject(file.toStdWString(), HookDllPath(), &pid, &error)) {
        SetStatus(QStringLiteral("Launch/injection: %1").arg(QString::fromStdWString(error)),
                  kError);
        return;
    }
    m_config.overlayMode = mirino::kOverlayInjected;
    m_injected = true;
    ApplyConfigToControls();
    m_active = true;
    ApplyOverlayStateUi();
    UpdateOverlay();
    RefreshProcesses();
    SetStatus(QStringLiteral("Game launched (PID %1) with injected overlay.").arg(pid), kInk);
    SaveSettings();
}

// ---------------------------------------------------------------------------
// Aggiornamenti automatici
// ---------------------------------------------------------------------------

void MainWindow::startAutoUpdateCheck() {
    if (m_busyUpdate) {
        return;
    }
    m_busyUpdate = true;
    const std::wstring current = RECROSSHAIR_VERSION_W;
    std::thread([this, current]() {
        const updater::CheckResult result = updater::CheckLatest(current);
        QMetaObject::invokeMethod(
            this, [this, result] { OnUpdateChecked(result); }, Qt::QueuedConnection);
    }).detach();
}

void MainWindow::OnUpdateChecked(const updater::CheckResult& result) {
    m_busyUpdate = false;
    if (!result.ok || !result.info.available) {
        return;
    }
    m_updateInfo = result.info;

    QString message = QStringLiteral("ReCrosshair v%1 is available (installed v%2).\n\n")
                          .arg(QString::fromStdWString(m_updateInfo.version),
                               QStringLiteral(RECROSSHAIR_VERSION_A));
    const QString notes = QString::fromStdWString(m_updateInfo.notes).simplified();
    if (!notes.isEmpty()) {
        message += notes.left(400) + QStringLiteral("\n\n");
    }
    message += QStringLiteral("Do you want to install it now? ReCrosshair closes, updates and "
                              "restarts. Your settings stay.");

    if (QMessageBox::question(this, QStringLiteral("ReCrosshair — update available"),
                              message, QMessageBox::Yes | QMessageBox::No,
                              QMessageBox::Yes) != QMessageBox::Yes) {
        SetStatus(QStringLiteral("Update v%1 available (postponed).")
                      .arg(QString::fromStdWString(m_updateInfo.version)),
                  kMuted);
        return;
    }
    StartUpdateDownload();
}

void MainWindow::StartUpdateDownload() {
    if (m_busyUpdate || m_updateInfo.url.empty()) {
        return;
    }
    m_busyUpdate = true;
    SetStatus(QStringLiteral("Downloading ReCrosshair v%1...")
                  .arg(QString::fromStdWString(m_updateInfo.version)),
              kMuted);

    std::wstring version = m_updateInfo.version;
    for (wchar_t& c : version) {
        if (!((c >= L'0' && c <= L'9') || c == L'.')) {
            c = L'_';
        }
    }
    const std::wstring url = m_updateInfo.url;
    const std::wstring path = updater::UpdateDirectory() + L"\\ReCrosshair-" + version + L".exe";
    std::thread([this, url, path]() {
        std::wstring error;
        const bool ok = updater::DownloadAsset(url, path, &error);
        QMetaObject::invokeMethod(
            this,
            [this, ok, path, error] {
                OnUpdateDownloaded(ok, QString::fromStdWString(path),
                                   QString::fromStdWString(error));
            },
            Qt::QueuedConnection);
    }).detach();
}

void MainWindow::OnUpdateDownloaded(bool ok, const QString& path, const QString& error) {
    m_busyUpdate = false;
    if (!ok) {
        SetStatus(QStringLiteral("Update download failed."), kError);
        QMessageBox::warning(this, QStringLiteral("ReCrosshair — update"),
                             QStringLiteral("Download failed.\n\n%1\n\nReCrosshair keeps the "
                                            "installed version.")
                                 .arg(error));
        return;
    }
    m_updatePath = path.toStdWString();
    SetStatus(QStringLiteral("Installing ReCrosshair v%1...")
                  .arg(QString::fromStdWString(m_updateInfo.version)),
              kMuted);
    ApplyDownloadedUpdate();
}

void MainWindow::ApplyDownloadedUpdate() {
    if (m_updatePath.empty()) {
        return;
    }
    SaveSettings();
    std::wstring error;
    if (!updater::ApplyUpdateAndRestart(m_updatePath, &error)) {
        m_updatePath.clear();
        SetStatus(QStringLiteral("Update installation failed."), kError);
        QMessageBox::warning(this, QStringLiteral("ReCrosshair — update"),
                             QStringLiteral("Update failed.\n\n%1")
                                 .arg(QString::fromStdWString(error)));
        return;
    }
    m_quit = true;
    QApplication::quit();
}

// ---------------------------------------------------------------------------
// Tray
// ---------------------------------------------------------------------------

void MainWindow::CreateTray() {
    if (!QSystemTrayIcon::isSystemTrayAvailable()) {
        return;
    }
    m_tray = new QSystemTrayIcon(AppIcon(), this);
    m_tray->setToolTip(QStringLiteral("ReCrosshair — crosshair off"));

    auto* menu = new QMenu;
    menu->setStyleSheet(QStringLiteral(
        "QMenu { background: #18181B; color: #FAFAFB; border: 1px solid #2C2C30; padding: 6px; }"
        "QMenu::item { padding: 6px 18px; border-radius: 6px; }"
        "QMenu::item:selected { background: #FAFAFB; color: #0F0F11; }"
        "QMenu::separator { height: 1px; background: #2C2C30; margin: 4px 8px; }"));

    QAction* show = menu->addAction(QStringLiteral("Open ReCrosshair"));
    connect(show, &QAction::triggered, this, [this] {
        showNormal();
        raise();
        activateWindow();
    });
    menu->addSeparator();
    m_trayToggle = menu->addAction(QStringLiteral("Turn crosshair on"));
    m_trayToggle->setCheckable(true);
    connect(m_trayToggle, &QAction::triggered, this, &MainWindow::ToggleOverlay);
    menu->addSeparator();
    QAction* quit = menu->addAction(QStringLiteral("Quit"));
    connect(quit, &QAction::triggered, this, [this] {
        m_quit = true;
        QApplication::quit();
    });

    m_tray->setContextMenu(menu);
    connect(m_tray, &QSystemTrayIcon::activated, this,
            [this](QSystemTrayIcon::ActivationReason reason) {
                if (reason == QSystemTrayIcon::Trigger ||
                    reason == QSystemTrayIcon::DoubleClick) {
                    showNormal();
                    raise();
                    activateWindow();
                }
            });
    m_tray->show();
    ApplyOverlayStateUi();
}

void MainWindow::closeEvent(QCloseEvent* event) {
    if (m_quit) {
        SaveSettings();
        event->accept();
        return;
    }
    SaveSettings();
    hide();
    event->ignore();
    if (!m_closeHintShown && m_tray) {
        m_tray->showMessage(QStringLiteral("ReCrosshair stays in the background"),
                            QStringLiteral("Use the tray icon to turn the crosshair on or off."),
                            QSystemTrayIcon::Information, 4000);
        m_closeHintShown = true;
    }
}
