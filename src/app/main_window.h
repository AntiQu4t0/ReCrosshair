#pragma once

#include "app/external_overlay.h"
#include "app/ui_helpers.h"
#include "app/ui_widgets.h"
#include "app/updater.h"
#include "common/config.h"

#include <QMainWindow>
#include <QString>

#include <string>
#include <vector>

using namespace ui;

class QAction;
class QComboBox;
class QDragEnterEvent;
class QDropEvent;
class QGridLayout;
class QLineEdit;
class QStackedWidget;
class QSystemTrayIcon;
class QTimer;

struct SavedPreset {
    QString name;
    QString code;
    mirino::CrosshairConfig config;
};

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(bool headless = false, QWidget* parent = nullptr);
    ~MainWindow() override;

    void startAutoUpdateCheck();
    void selectTab(int index);
    void selectMode(int index);

protected:
    void closeEvent(QCloseEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dropEvent(QDropEvent* event) override;

private:
    // Costruzione dell'interfaccia (main_window_ui.cpp)
    void BuildUi();
    QWidget* BuildSidebar();
    QWidget* BuildTopBar();
    QWidget* BuildCrosshairPage();
    QWidget* BuildOverlayPage();
    QWidget* BuildLibraryPage();
    QWidget* BuildSourcesPage();
    QWidget* BuildFooter();
    void SelectPage(int index, bool animate = true);
    void ApplyConfigToControls();
    void UpdateSourceRows();
    void SetOverlayMode(int index, bool announce);
    void ApplyOverlayStateUi();
    void OpenSourceTab(int source);

    // Impostazioni, libreria e immagini (main_window_store.cpp)
    void LoadSettings();
    void SaveSettings() const;
    void SavePresets() const;
    void ScheduleSave();
    int FindPresetIndex(const QString& name) const;
    QImage RenderPresetPreview(const SavedPreset& preset, bool* missingImage) const;
    void RefreshLibrary();
    void UpdateLibraryBadge();
    void SaveCurrentCrosshair();
    void LoadPreset(const QString& name);
    void RenamePreset(const QString& name);
    void DeletePreset(const QString& name);
    void ImportImagePath(const QString& sourcePath);
    void BrowseImage();

    // Stato, anteprima e comandi (main_window_core.cpp)
    void RefreshPreview();
    void EnsureImageLoaded();
    void UpdateOverlay();
    void PublishShared();
    void ToggleOverlay();
    void SetStatus(const QString& text, const QColor& color);
    void SetImportStatus(const QString& text, const QColor& color);
    void ConfigChanged();
    void ImportCode();
    void PickColor(bool outline);
    void ResetAppearance();
    int SliderRawFromConfig(int index) const;
    void ApplySliderToConfig(int index, int raw);
    void RefreshMonitors();
    void RefreshProcesses();
    void UpdateModeVisibility();
    void InjectSelectedProcess();
    void LaunchAndInject();

    // Aggiornamenti automatici (main_window_core.cpp)
    void StartUpdateDownload();
    void OnUpdateChecked(const updater::CheckResult& result);
    void OnUpdateDownloaded(bool ok, const QString& path, const QString& error);
    void ApplyDownloadedUpdate();

    // Tray e chiusura (main_window_core.cpp)
    void CreateTray();

    mirino::CrosshairConfig m_config;
    QString m_codeText;
    QString m_imagePathLoaded;
    FILETIME m_imageTime{};
    mirino::Bitmap m_imageCache;
    bool m_active = false;
    bool m_injected = false;
    bool m_headless = false;
    bool m_busyUpdate = false;
    bool m_quit = false;
    bool m_closeHintShown = false;
    std::wstring m_updatePath;
    updater::ReleaseInfo m_updateInfo;

    std::vector<MonitorInfo> m_monitors;
    std::vector<ProcessInfo> m_processes;
    std::vector<SavedPreset> m_presets;

    QLabel* m_pageTitle = nullptr;
    QLabel* m_pageSubtitle = nullptr;
    QStackedWidget* m_pages = nullptr;
    NavButton* m_nav[4] = {};
    GlowButton* m_saveButton = nullptr;
    QLabel* m_sideState = nullptr;
    StatusDot* m_sideDot = nullptr;
    QWidget* m_libraryContainer = nullptr;
    QGridLayout* m_libraryGrid = nullptr;

    PreviewPanel* m_preview = nullptr;
    QLabel* m_statusLabel = nullptr;
    QLabel* m_importLabel = nullptr;
    StatusDot* m_statusDot = nullptr;
    QLineEdit* m_codeEdit = nullptr;
    QWidget* m_codeRow = nullptr;
    QWidget* m_codeHintRow = nullptr;
    DropZone* m_dropZone = nullptr;
    SegmentedTabs* m_sourceTabs = nullptr;
    ChoiceTile* m_modeTiles[2] = {};
    GlowButton* m_toggleButton = nullptr;
    QLabel* m_toggleHint = nullptr;
    QComboBox* m_shapeCombo = nullptr;
    QComboBox* m_monitorCombo = nullptr;
    QComboBox* m_processCombo = nullptr;
    QWidget* m_processRow = nullptr;
    QWidget* m_actionsRow = nullptr;
    GlowButton* m_colorButton = nullptr;
    GlowButton* m_outlineColorButton = nullptr;
    ToggleSwitch* m_tStyleSwitch = nullptr;
    ToggleSwitch* m_outerSwitch = nullptr;
    ToggleSwitch* m_scaleSwitch = nullptr;
    SmoothSlider* m_sliders[9] = {};
    QLabel* m_sliderValues[9] = {};
    QSystemTrayIcon* m_tray = nullptr;
    QAction* m_trayToggle = nullptr;
    QTimer* m_saveTimer = nullptr;
    ExternalOverlay m_overlay;
    mirino::SharedState* m_shared = nullptr;
    HANDLE m_sharedMapping = nullptr;
};
