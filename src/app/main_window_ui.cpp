// Interfaccia della finestra principale: pannello laterale, barra del titolo e
// le quattro pagine (Crosshair, Libreria, Overlay, Da dove importare).

#include "app/main_window.h"
#include "app/injector.h"
#include "app/ui_helpers.h"
#include "app/ui_theme.h"
#include "app/ui_widgets.h"
#include "version.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>
#include <shellapi.h>

#include <QAbstractAnimation>
#include <QAction>
#include <QComboBox>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileInfo>
#include <QFrame>
#include <QGraphicsDropShadowEffect>
#include <QGraphicsOpacityEffect>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QMimeData>
#include <QPainter>
#include <QPainterPath>
#include <QPropertyAnimation>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QSystemTrayIcon>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <functional>

using namespace ui;

namespace {

// Pannello laterale: sfondo scuro, bordo destro e angoli sinistri arrotondati.
class Sidebar : public QWidget {
public:
    explicit Sidebar(QWidget* parent = nullptr) : QWidget(parent) { setFixedWidth(224); }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        QPainterPath clip;
        clip.addRoundedRect(QRectF(0, 0, width() + 24, height()), 15, 15);
        painter.save();
        painter.setClipPath(clip);
        painter.fillRect(rect(), kSidebar);
        painter.restore();
        painter.setPen(QPen(kLine, 1.0));
        painter.drawLine(QPointF(width() - 0.5, 0), QPointF(width() - 0.5, height()));
    }
};

// Marchio: quadrato bianco con il mirino scuro.
class LogoMark : public QWidget {
public:
    explicit LogoMark(QWidget* parent = nullptr) : QWidget(parent) { setFixedSize(36, 36); }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(Qt::NoPen);
        painter.setBrush(kInk);
        painter.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 9, 9);
        DrawIcon(painter, QStringLiteral("crosshair"), QRectF(9, 9, 18, 18), kOnAccent);
    }
};

// Riquadro con icona SVG per le schede della pagina "Da dove importare".
class IconTile : public QWidget {
public:
    explicit IconTile(const QString& icon, QWidget* parent = nullptr)
        : QWidget(parent), m_icon(icon) {
        setFixedSize(42, 42);
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(Qt::NoPen);
        painter.setBrush(kRaised);
        painter.drawRoundedRect(QRectF(rect()), 10, 10);
        DrawIcon(painter, m_icon, QRectF(11, 11, 20, 20), kInk);
    }

private:
    QString m_icon;
};

void OpenUrl(const wchar_t* url) {
    ShellExecuteW(nullptr, L"open", url, nullptr, nullptr, SW_SHOWNORMAL);
}

}  // namespace

// ---------------------------------------------------------------------------
// Ciclo di vita
// ---------------------------------------------------------------------------

MainWindow::MainWindow(bool headless, QWidget* parent)
    : QMainWindow(parent), m_headless(headless) {
    setWindowTitle(QStringLiteral("ReCrosshair"));
    setWindowIcon(AppIcon());
    setWindowFlags(Qt::Window | Qt::FramelessWindowHint);
    setAttribute(Qt::WA_TranslucentBackground);
    setAcceptDrops(true);
    setMinimumSize(1240, 840);
    resize(1280, 880);

    updater::CleanupPreviousVersion();
    mirino::DefaultConfig(&m_config);
    LoadSettings();

    m_sharedMapping = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0,
                                         sizeof(mirino::SharedState), mirino::kSharedName);
    if (m_sharedMapping) {
        void* view = MapViewOfFile(m_sharedMapping, FILE_MAP_ALL_ACCESS, 0, 0,
                                   sizeof(mirino::SharedState));
        if (view) {
            m_shared = static_cast<mirino::SharedState*>(view);
            ZeroMemory(m_shared, sizeof(mirino::SharedState));
            mirino::PublishConfig(m_shared, m_config, false);
        }
    }

    m_saveTimer = new QTimer(this);
    m_saveTimer->setSingleShot(true);
    m_saveTimer->setInterval(400);
    connect(m_saveTimer, &QTimer::timeout, this, [this] { SaveSettings(); });

    BuildUi();
    ApplyConfigToControls();
    RefreshMonitors();
    RefreshProcesses();
    RefreshPreview();
    RefreshLibrary();
    UpdateLibraryBadge();
    ApplyOverlayStateUi();
    if (!m_headless) {
        CreateTray();
    }
}

MainWindow::~MainWindow() {
    m_overlay.Hide();
    if (m_shared) {
        UnmapViewOfFile(m_shared);
        m_shared = nullptr;
    }
    if (m_sharedMapping) {
        CloseHandle(m_sharedMapping);
        m_sharedMapping = nullptr;
    }
    if (m_tray) {
        m_tray->hide();
        delete m_tray;
        m_tray = nullptr;
    }
}

// ---------------------------------------------------------------------------
// Costruzione dell'interfaccia
// ---------------------------------------------------------------------------

void MainWindow::BuildUi() {
    auto* container = new QWidget;
    container->setAttribute(Qt::WA_TranslucentBackground);
    auto* outer = new QVBoxLayout(container);
    outer->setContentsMargins(12, 12, 12, 12);

    auto* frame = new Frame;
    auto* shadow = new QGraphicsDropShadowEffect(frame);
    shadow->setBlurRadius(36);
    shadow->setOffset(0, 10);
    shadow->setColor(QColor(0, 0, 0, 120));
    frame->setGraphicsEffect(shadow);
    outer->addWidget(frame);

    auto* layout = new QHBoxLayout(frame);
    layout->setContentsMargins(1, 1, 1, 1);
    layout->setSpacing(0);
    layout->addWidget(BuildSidebar());

    auto* mainColumn = new QWidget;
    auto* mainLayout = new QVBoxLayout(mainColumn);
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->setSpacing(0);
    mainLayout->addWidget(BuildTopBar());

    auto* pagesWrap = new QWidget;
    auto* pagesLayout = new QVBoxLayout(pagesWrap);
    pagesLayout->setContentsMargins(26, 2, 26, 6);
    pagesLayout->setSpacing(0);
    m_pages = new QStackedWidget;
    m_pages->addWidget(BuildCrosshairPage());
    m_pages->addWidget(BuildLibraryPage());
    m_pages->addWidget(BuildOverlayPage());
    m_pages->addWidget(BuildSourcesPage());
    pagesLayout->addWidget(m_pages);
    mainLayout->addWidget(pagesWrap, 1);
    mainLayout->addWidget(BuildFooter());
    layout->addWidget(mainColumn, 1);

    setCentralWidget(container);
    SelectPage(0, false);
}

QWidget* MainWindow::BuildSidebar() {
    auto* side = new Sidebar;
    auto* layout = new QVBoxLayout(side);
    layout->setContentsMargins(14, 18, 14, 14);
    layout->setSpacing(4);

    auto* brand = new QWidget;
    auto* brandLayout = new QHBoxLayout(brand);
    brandLayout->setContentsMargins(4, 0, 0, 0);
    brandLayout->setSpacing(10);
    brandLayout->addWidget(new LogoMark);
    auto* brandText = new QWidget;
    auto* textLayout = new QVBoxLayout(brandText);
    textLayout->setContentsMargins(0, 0, 0, 0);
    textLayout->setSpacing(0);
    textLayout->addWidget(Label(QStringLiteral("ReCrosshair"), kInk, 13, QFont::DemiBold));
    textLayout->addWidget(
        Label(QStringLiteral("v") + QStringLiteral(RECROSSHAIR_VERSION_A), kMuted, 8));
    brandLayout->addWidget(brandText, 1);
    layout->addWidget(brand);
    layout->addSpacing(20);

    const QString names[4] = {QStringLiteral("Crosshair"), QStringLiteral("Library"),
                              QStringLiteral("Overlay"), QStringLiteral("Import from")};
    const QString icons[4] = {QStringLiteral("crosshair"), QStringLiteral("library"),
                              QStringLiteral("overlay"), QStringLiteral("globe")};
    for (int i = 0; i < 4; ++i) {
        m_nav[i] = new NavButton(icons[i], names[i]);
        connect(m_nav[i], &QAbstractButton::clicked, this, [this, i] { selectTab(i); });
        layout->addWidget(m_nav[i]);
    }
    layout->addStretch(1);

    auto* statusCard = new Card;
    auto* statusLayout = statusCard->body();
    statusLayout->setContentsMargins(12, 10, 12, 10);
    statusLayout->setSpacing(4);
    auto* statusRow = new QHBoxLayout;
    statusRow->setContentsMargins(0, 0, 0, 0);
    statusRow->setSpacing(8);
    m_sideDot = new StatusDot;
    statusRow->addWidget(m_sideDot, 0, Qt::AlignVCenter);
    auto* statusText = new QVBoxLayout;
    statusText->setContentsMargins(0, 0, 0, 0);
    statusText->setSpacing(0);
    statusText->addWidget(Label(QStringLiteral("Overlay"), kMuted, 8));
    m_sideState = Label(QStringLiteral("Off"), kInk, 10, QFont::DemiBold);
    statusText->addWidget(m_sideState);
    statusRow->addLayout(statusText, 1);
    statusLayout->addLayout(statusRow);
    layout->addWidget(statusCard);
    return side;
}

QWidget* MainWindow::BuildTopBar() {
    auto* bar = new DragArea;
    bar->setFixedHeight(80);
    auto* layout = new QHBoxLayout(bar);
    layout->setContentsMargins(26, 16, 16, 8);
    layout->setSpacing(10);

    auto* titles = new QVBoxLayout;
    titles->setContentsMargins(0, 0, 0, 0);
    titles->setSpacing(1);
    m_pageTitle = Label(QStringLiteral("Crosshair"), kInk, 19, QFont::DemiBold);
    m_pageTitle->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_pageSubtitle = Label(QString(), kMuted, 9);
    m_pageSubtitle->setAttribute(Qt::WA_TransparentForMouseEvents);
    titles->addWidget(m_pageTitle);
    titles->addWidget(m_pageSubtitle);
    layout->addLayout(titles);
    layout->addStretch(1);

    m_saveButton = new GlowButton(QStringLiteral("Save"), GlowButton::Primary,
                                  QStringLiteral("bookmark"));
    m_saveButton->setFixedWidth(104);
    m_saveButton->setToolTip(QStringLiteral("Save the current crosshair to the Library"));
    connect(m_saveButton, &QAbstractButton::clicked, this, &MainWindow::SaveCurrentCrosshair);
    layout->addWidget(m_saveButton, 0, Qt::AlignVCenter);
    layout->addSpacing(4);

    auto* minimize = new WindowButton(WindowButton::Minimize);
    auto* close = new WindowButton(WindowButton::Close);
    connect(minimize, &QAbstractButton::clicked, this, &QWidget::showMinimized);
    connect(close, &QAbstractButton::clicked, this, &QWidget::close);
    layout->addWidget(minimize, 0, Qt::AlignVCenter);
    layout->addWidget(close, 0, Qt::AlignVCenter);
    return bar;
}

QWidget* MainWindow::BuildCrosshairPage() {
    auto* page = new QWidget;
    auto* root = new QHBoxLayout(page);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(16);

    m_preview = new PreviewPanel;
    root->addWidget(m_preview, 1);

    auto* right = new QWidget;
    right->setFixedWidth(502);
    auto* layout = new QVBoxLayout(right);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(12);

    // --- Sorgente ---
    auto* sourceCard = new Card;
    auto* sourceLayout = sourceCard->body();
    auto* sourceHeader = new QHBoxLayout;
    sourceHeader->setContentsMargins(0, 0, 0, 0);
    sourceHeader->setSpacing(8);
    sourceHeader->addWidget(SectionLabel(QStringLiteral("Source")));
    sourceHeader->addStretch(1);
    m_sourceTabs = new SegmentedTabs({QStringLiteral("Code"), QStringLiteral("Image")}, 28);
    m_sourceTabs->setFixedWidth(190);
    connect(m_sourceTabs, &SegmentedTabs::currentChanged, this, [this](int index) {
        m_config.source = index == 0 ? mirino::kSourceCode : mirino::kSourceImage;
        if (m_config.source == mirino::kSourceImage) {
            EnsureImageLoaded();
        }
        UpdateSourceRows();
        SetImportStatus(index == 0
                            ? QStringLiteral("Ready. Paste a code and press Import.")
                            : QStringLiteral("Drag an image or press Browse."),
                        kMuted);
        ConfigChanged();
    });
    sourceHeader->addWidget(m_sourceTabs);
    sourceLayout->addLayout(sourceHeader);

    m_codeRow = new QWidget;
    auto* codeLayout = new QHBoxLayout(m_codeRow);
    codeLayout->setContentsMargins(0, 0, 0, 0);
    codeLayout->setSpacing(8);
    m_codeEdit = new QLineEdit(m_codeText);
    m_codeEdit->setPlaceholderText(QStringLiteral("Paste a CS2 or VALORANT code here..."));
    m_codeEdit->setMinimumHeight(36);
    m_codeEdit->setAcceptDrops(false);
    m_codeEdit->setStyleSheet(QStringLiteral(
        "QLineEdit { background: #0F0F11; color: #FAFAFB; border: 1px solid #2C2C30; "
        "border-radius: 8px; padding: 0 10px; selection-background-color: #FAFAFB; "
        "selection-color: #0F0F11; }"
        "QLineEdit:focus { border: 1px solid #FAFAFB; }"));
    connect(m_codeEdit, &QLineEdit::returnPressed, this, &MainWindow::ImportCode);
    auto* importButton = new GlowButton(QStringLiteral("Import"), GlowButton::Primary,
                                        QStringLiteral("arrow-right"));
    importButton->setFixedSize(116, 36);
    connect(importButton, &QAbstractButton::clicked, this, &MainWindow::ImportCode);
    codeLayout->addWidget(m_codeEdit, 1);
    codeLayout->addWidget(importButton);
    sourceLayout->addWidget(m_codeRow);

    m_codeHintRow = new QWidget;
    auto* hintLayout = new QHBoxLayout(m_codeHintRow);
    hintLayout->setContentsMargins(0, 0, 0, 0);
    hintLayout->setSpacing(6);
    hintLayout->addWidget(
        Label(QStringLiteral("Where do I find the code?"), kMuted, 9));
    auto* hintLink = new TextLink(QStringLiteral("CS2 and VALORANT: open \"Import from\""));
    connect(hintLink, &QAbstractButton::clicked, this, [this] { selectTab(3); });
    hintLayout->addWidget(hintLink);
    hintLayout->addStretch(1);
    sourceLayout->addWidget(m_codeHintRow);

    m_dropZone = new DropZone;
    connect(m_dropZone, &DropZone::browseRequested, this, &MainWindow::BrowseImage);
    connect(m_dropZone, &DropZone::fileDropped, this, &MainWindow::ImportImagePath);
    sourceLayout->addWidget(m_dropZone);

    m_importLabel = Label(QString(), kMuted, 9);
    m_importLabel->setFixedHeight(18);
    sourceLayout->addWidget(m_importLabel);
    layout->addWidget(sourceCard);

    // --- Aspetto ---
    auto* lookCard = new Card;
    auto* lookLayout = lookCard->body();
    auto* lookHeader = new QHBoxLayout;
    lookHeader->setContentsMargins(0, 0, 0, 0);
    lookHeader->setSpacing(8);
    lookHeader->addWidget(SectionLabel(QStringLiteral("Appearance")));
    lookHeader->addStretch(1);
    auto* resetButton = new GlowButton(QStringLiteral("Reset"), GlowButton::Secondary,
                                       QStringLiteral("refresh"));
    resetButton->setFixedHeight(26);
    resetButton->setMinimumWidth(112);
    QFont resetFont = resetButton->font();
    resetFont.setPointSizeF(8.0);
    resetButton->setFont(resetFont);
    connect(resetButton, &QAbstractButton::clicked, this, &MainWindow::ResetAppearance);
    lookHeader->addWidget(resetButton);
    lookLayout->addLayout(lookHeader);

    auto* sliderBox = new QWidget;
    auto* sliderLayout = new QVBoxLayout(sliderBox);
    sliderLayout->setContentsMargins(0, 0, 0, 0);
    sliderLayout->setSpacing(1);
    for (int i = 0; i < 9; ++i) {
        auto* row = new QWidget;
        row->setFixedHeight(22);
        auto* rowLayout = new QHBoxLayout(row);
        rowLayout->setContentsMargins(0, 0, 0, 0);
        rowLayout->setSpacing(8);

        auto* name = Label(QString::fromUtf8(kSliders[i].label), kMuted, 9);
        name->setFixedWidth(74);
        rowLayout->addWidget(name);

        m_sliders[i] = new SmoothSlider;
        m_sliders[i]->setRange(kSliders[i].minRaw, kSliders[i].maxRaw);
        connect(m_sliders[i], &SmoothSlider::valueChanged, this, [this, i](int raw) {
            ApplySliderToConfig(i, raw);
            if (m_sliderValues[i]) {
                m_sliderValues[i]->setText(FormatSlider(i, raw));
            }
            ConfigChanged();
        });
        rowLayout->addWidget(m_sliders[i], 1);

        m_sliderValues[i] = Label(QStringLiteral("0"), kInk, 9);
        m_sliderValues[i]->setFixedWidth(52);
        m_sliderValues[i]->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        rowLayout->addWidget(m_sliderValues[i]);
        sliderLayout->addWidget(row);
    }
    lookLayout->addWidget(sliderBox);
    layout->addWidget(lookCard);

    // --- Extra ---
    auto* extraCard = new Card;
    auto* extraLayout = extraCard->body();
    extraLayout->addWidget(SectionLabel(QStringLiteral("Extra")));

    auto* colors = new QWidget;
    auto* colorsLayout = new QHBoxLayout(colors);
    colorsLayout->setContentsMargins(0, 0, 0, 0);
    colorsLayout->setSpacing(8);
    m_colorButton = new GlowButton(QStringLiteral("Color"), GlowButton::Secondary);
    m_outlineColorButton = new GlowButton(QStringLiteral("Outline"), GlowButton::Secondary);
    m_colorButton->setFixedHeight(32);
    m_outlineColorButton->setFixedHeight(32);
    connect(m_colorButton, &QAbstractButton::clicked, this, [this] { PickColor(false); });
    connect(m_outlineColorButton, &QAbstractButton::clicked, this, [this] { PickColor(true); });
    colorsLayout->addWidget(m_colorButton, 1);
    colorsLayout->addWidget(m_outlineColorButton, 1);
    extraLayout->addWidget(colors);

    auto* switches = new QWidget;
    auto* switchesLayout = new QHBoxLayout(switches);
    switchesLayout->setContentsMargins(0, 0, 0, 0);
    switchesLayout->setSpacing(18);
    m_tStyleSwitch = new ToggleSwitch(QStringLiteral("T Style"));
    m_outerSwitch = new ToggleSwitch(QStringLiteral("Outer lines"));
    connect(m_tStyleSwitch, &QAbstractButton::clicked, this, [this](bool on) {
        m_config.tStyle = on ? 1 : 0;
        ConfigChanged();
    });
    connect(m_outerSwitch, &QAbstractButton::clicked, this, [this](bool on) {
        m_config.outer.enabled = on ? 1 : 0;
        ConfigChanged();
    });
    switchesLayout->addWidget(m_tStyleSwitch);
    switchesLayout->addWidget(m_outerSwitch);
    switchesLayout->addStretch(1);
    extraLayout->addWidget(switches);

    m_scaleSwitch = new ToggleSwitch(QStringLiteral("Scale with resolution"));
    connect(m_scaleSwitch, &QAbstractButton::clicked, this, [this](bool on) {
        m_config.resolutionMode = on ? mirino::kScaleWithHeight : mirino::kAbsolutePixels;
        ConfigChanged();
    });
    extraLayout->addWidget(m_scaleSwitch);

    auto* shapeRow = new QWidget;
    auto* shapeLayout = new QHBoxLayout(shapeRow);
    shapeLayout->setContentsMargins(0, 0, 0, 0);
    shapeLayout->setSpacing(8);
    auto* shapeLabel = Label(QStringLiteral("Shape"), kMuted, 9);
    shapeLabel->setFixedWidth(74);
    m_shapeCombo = new QComboBox;
    m_shapeCombo->addItems({QStringLiteral("Cross"), QStringLiteral("Circle"),
                            QStringLiteral("Square"), QStringLiteral("Dot only"),
                            QStringLiteral("Quad")});
    m_shapeCombo->setMinimumHeight(32);
    connect(m_shapeCombo, &QComboBox::currentIndexChanged, this, [this](int index) {
        m_config.shape = index;
        ConfigChanged();
    });
    shapeLayout->addWidget(shapeLabel);
    shapeLayout->addWidget(m_shapeCombo, 1);
    extraLayout->addWidget(shapeRow);
    layout->addWidget(extraCard);

    layout->addStretch(1);
    root->addWidget(right);
    return page;
}

QWidget* MainWindow::BuildOverlayPage() {
    auto* page = new QWidget;
    auto* root = new QHBoxLayout(page);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(16);

    auto* left = new QWidget;
    left->setFixedWidth(502);
    auto* leftLayout = new QVBoxLayout(left);
    leftLayout->setContentsMargins(0, 0, 0, 0);
    leftLayout->setSpacing(12);

    // --- Modalità ---
    auto* modeCard = new Card;
    auto* modeLayout = modeCard->body();
    modeLayout->setSpacing(10);
    modeLayout->addWidget(SectionLabel(QStringLiteral("Mode")));
    auto* tiles = new QHBoxLayout;
    tiles->setContentsMargins(0, 0, 0, 0);
    tiles->setSpacing(10);
    m_modeTiles[0] = new ChoiceTile(QStringLiteral("monitor"), QStringLiteral("External"),
                                    QStringLiteral("Does not touch the game"));
    m_modeTiles[1] = new ChoiceTile(QStringLiteral("crosshair"), QStringLiteral("Injected"),
                                    QStringLiteral("Exclusive fullscreen"));
    connect(m_modeTiles[0], &QAbstractButton::clicked, this, [this] { SetOverlayMode(0, true); });
    connect(m_modeTiles[1], &QAbstractButton::clicked, this, [this] { SetOverlayMode(1, true); });
    tiles->addWidget(m_modeTiles[0], 1);
    tiles->addWidget(m_modeTiles[1], 1);
    modeLayout->addLayout(tiles);
    leftLayout->addWidget(modeCard);

    // --- Schermo ---
    auto* screenCard = new Card;
    auto* screenLayout = screenCard->body();
    screenLayout->addWidget(SectionLabel(QStringLiteral("Display")));

    auto* monitorRow = new QWidget;
    auto* monitorLayout = new QHBoxLayout(monitorRow);
    monitorLayout->setContentsMargins(0, 0, 0, 0);
    monitorLayout->setSpacing(8);
    auto* monitorLabel = Label(QStringLiteral("Monitor"), kMuted, 9);
    monitorLabel->setFixedWidth(74);
    m_monitorCombo = new QComboBox;
    m_monitorCombo->setMinimumHeight(34);
    m_monitorCombo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    connect(m_monitorCombo, &QComboBox::currentIndexChanged, this, [this](int index) {
        if (index < 0) {
            return;
        }
        m_config.monitorIndex = index;
        RefreshPreview();
        UpdateOverlay();
        ScheduleSave();
    });
    auto* refreshMonitors = new GlowButton(QStringLiteral("Refresh"), GlowButton::Secondary,
                                           QStringLiteral("refresh"));
    refreshMonitors->setFixedHeight(34);
    refreshMonitors->setMinimumWidth(104);
    QFont smallButtonFont = refreshMonitors->font();
    smallButtonFont.setPointSizeF(8.5);
    refreshMonitors->setFont(smallButtonFont);
    connect(refreshMonitors, &QAbstractButton::clicked, this, [this] {
        RefreshMonitors();
        SetStatus(QStringLiteral("Monitors refreshed."), kMuted);
    });
    monitorLayout->addWidget(monitorLabel);
    monitorLayout->addWidget(m_monitorCombo, 1);
    monitorLayout->addWidget(refreshMonitors);
    screenLayout->addWidget(monitorRow);

    m_processRow = new QWidget;
    auto* processLayout = new QHBoxLayout(m_processRow);
    processLayout->setContentsMargins(0, 0, 0, 0);
    processLayout->setSpacing(8);
    auto* processLabel = Label(QStringLiteral("Process"), kMuted, 9);
    processLabel->setFixedWidth(74);
    m_processCombo = new QComboBox;
    m_processCombo->setMinimumHeight(34);
    m_processCombo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    auto* refreshProcesses = new GlowButton(QStringLiteral("Refresh"), GlowButton::Secondary,
                                            QStringLiteral("refresh"));
    refreshProcesses->setFixedHeight(34);
    refreshProcesses->setMinimumWidth(104);
    refreshProcesses->setFont(smallButtonFont);
    connect(refreshProcesses, &QAbstractButton::clicked, this, [this] {
        RefreshProcesses();
        SetStatus(QStringLiteral("Process list refreshed (%1 windows).")
                      .arg(m_processes.size()),
                  kMuted);
    });
    processLayout->addWidget(processLabel);
    processLayout->addWidget(m_processCombo, 1);
    processLayout->addWidget(refreshProcesses);
    screenLayout->addWidget(m_processRow);
    leftLayout->addWidget(screenCard);

    // --- Azioni ---
    auto* actionCard = new Card;
    auto* actionLayout = actionCard->body();
    actionLayout->setSpacing(8);
    actionLayout->addWidget(SectionLabel(QStringLiteral("Actions")));
    m_toggleButton = new GlowButton(QStringLiteral("Activate overlay"), GlowButton::Primary,
                                    QStringLiteral("power"));
    m_toggleButton->setMinimumHeight(44);
    connect(m_toggleButton, &QAbstractButton::clicked, this, &MainWindow::ToggleOverlay);
    actionLayout->addWidget(m_toggleButton);
    m_toggleHint =
        Label(QStringLiteral("Inject into a process first to activate the overlay."), kMuted, 8);
    m_toggleHint->setWordWrap(true);
    actionLayout->addWidget(m_toggleHint);

    m_actionsRow = new QWidget;
    auto* actionsLayout = new QHBoxLayout(m_actionsRow);
    actionsLayout->setContentsMargins(0, 0, 0, 0);
    actionsLayout->setSpacing(8);
    auto* injectButton = new GlowButton(QStringLiteral("Inject into process"),
                                        GlowButton::Secondary, QStringLiteral("crosshair"));
    auto* launchButton =
        new GlowButton(QStringLiteral("Launch game and inject..."), GlowButton::Secondary);
    injectButton->setFont(smallButtonFont);
    launchButton->setFont(smallButtonFont);
    connect(injectButton, &QAbstractButton::clicked, this, &MainWindow::InjectSelectedProcess);
    connect(launchButton, &QAbstractButton::clicked, this, &MainWindow::LaunchAndInject);
    actionsLayout->addWidget(injectButton, 1);
    actionsLayout->addWidget(launchButton, 1);
    actionLayout->addWidget(m_actionsRow);
    leftLayout->addWidget(actionCard);
    leftLayout->addStretch(1);
    root->addWidget(left);

    // --- Come funziona ---
    auto* infoCard = new Card;
    auto* infoLayout = infoCard->body();
    infoLayout->setSpacing(8);
    infoLayout->addWidget(SectionLabel(QStringLiteral("How it works")));
    auto addBlock = [infoLayout](const QString& title, const QString& text) {
        infoLayout->addSpacing(4);
        infoLayout->addWidget(Label(title, kInk, 10, QFont::DemiBold));
        auto* body = Label(text, kMuted, 9);
        body->setWordWrap(true);
        body->setTextFormat(Qt::PlainText);
        infoLayout->addWidget(body);
    };
    addBlock(QStringLiteral("External (recommended)"),
             QStringLiteral("A transparent window sits above the game. It works in windowed, "
                            "borderless and fullscreen with Windows 10/11 \"Fullscreen "
                            "optimizations\". It does not inject anything into the game."));
    addBlock(QStringLiteral("Injected (exclusive fullscreen)"),
             QStringLiteral("A DLL draws the crosshair inside the game frame with a DXGI "
                            "Present (D3D11) hook. It is only needed for true exclusive "
                            "fullscreen. Anti-cheat software can detect it: ReCrosshair blocks "
                            "injection if it detects a known anti-cheat or a protected game."));
    infoLayout->addSpacing(2);
    auto* note = Label(QStringLiteral("D3D12 or Vulkan games: use the external overlay or "
                                      "borderless."),
                       kMuted, 8);
    note->setWordWrap(true);
    infoLayout->addWidget(note);
    root->addWidget(infoCard, 1, Qt::AlignTop);
    return page;
}

QWidget* MainWindow::BuildLibraryPage() {
    auto* page = new QWidget;
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    auto* scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setStyleSheet(QStringLiteral(
        "QScrollArea { background: transparent; border: none; }"
        "QScrollBar:vertical { background: transparent; width: 8px; margin: 0; }"
        "QScrollBar::handle:vertical { background: #3F3F46; border-radius: 4px; min-height: 28px; }"
        "QScrollBar::handle:vertical:hover { background: #71717A; }"
        "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }"
        "QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: transparent; }"));
    scroll->viewport()->setStyleSheet(QStringLiteral("background: transparent;"));

    m_libraryContainer = new QWidget;
    m_libraryContainer->setStyleSheet(QStringLiteral("background: transparent;"));
    m_libraryGrid = new QGridLayout(m_libraryContainer);
    m_libraryGrid->setContentsMargins(0, 0, 8, 6);
    m_libraryGrid->setHorizontalSpacing(14);
    m_libraryGrid->setVerticalSpacing(14);
    m_libraryGrid->setAlignment(Qt::AlignTop);
    for (int c = 0; c < 3; ++c) {
        m_libraryGrid->setColumnStretch(c, 1);
    }
    scroll->setWidget(m_libraryContainer);
    layout->addWidget(scroll);
    return page;
}

QWidget* MainWindow::BuildSourcesPage() {
    auto* page = new QWidget;
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(12);

    auto addSourceCard = [this, layout](const QString& icon, const QString& title,
                                        const QString& format, const QString& text,
                                        const QString& buttonText, const QString& buttonIcon,
                                        std::function<void()> action) {
        auto* card = new Card;
        auto* body = card->body();
        body->setContentsMargins(16, 14, 16, 14);
        auto* row = new QHBoxLayout;
        row->setContentsMargins(0, 0, 0, 0);
        row->setSpacing(14);
        row->addWidget(new IconTile(icon), 0, Qt::AlignTop);

        auto* textColumn = new QVBoxLayout;
        textColumn->setContentsMargins(0, 0, 0, 0);
        textColumn->setSpacing(3);
        auto* titleRow = new QHBoxLayout;
        titleRow->setContentsMargins(0, 0, 0, 0);
        titleRow->setSpacing(8);
        titleRow->addWidget(Label(title, kInk, 11, QFont::DemiBold));
        auto* badge = Label(format, kMuted, 8);
        badge->setStyleSheet(QStringLiteral(
            "color: #A1A1AA; background: #222226; border-radius: 6px; padding: 2px 8px;"));
        titleRow->addWidget(badge, 0, Qt::AlignVCenter | Qt::AlignLeft);
        titleRow->addStretch(1);
        textColumn->addLayout(titleRow);
        auto* description = Label(text, kMuted, 9);
        description->setWordWrap(true);
        description->setTextFormat(Qt::PlainText);
        textColumn->addWidget(description);
        row->addLayout(textColumn, 1);

        auto* button = new GlowButton(buttonText, GlowButton::Secondary, buttonIcon);
        button->setFixedHeight(34);
        QFont buttonFont = button->font();
        buttonFont.setPointSizeF(8.5);
        button->setFont(buttonFont);
        connect(button, &QAbstractButton::clicked, this, [action] { action(); });
        row->addWidget(button, 0, Qt::AlignVCenter);
        body->addLayout(row);
        layout->addWidget(card);
    };

    addSourceCard(
        QStringLiteral("crosshair"),
        QStringLiteral("CS2 pro crosshairs on ProSettings"), QStringLiteral("CS2"),
        QStringLiteral("Open the database, pick a player and copy the crosshair code. "
                       "Paste it in the Crosshair tab and press Import. Codes start with CS "
                       "or CSGO-."),
        QStringLiteral("Open prosettings.net"), QStringLiteral("external"),
        [] { OpenUrl(L"https://prosettings.net/tools/cs2-crosshair-database/"); });

    addSourceCard(
        QStringLiteral("crosshair"),
        QStringLiteral("VALORANT pro crosshairs on ProSettings"), QStringLiteral("VALORANT"),
        QStringLiteral("Open the database, pick a player and copy the crosshair code. "
                       "Paste it in the Crosshair tab and press Import. Codes start with 0;P;."),
        QStringLiteral("Open prosettings.net"), QStringLiteral("external"),
        [] { OpenUrl(L"https://prosettings.net/tools/valorant-crosshair-database/"); });

    addSourceCard(
        QStringLiteral("gamepad"),
        QStringLiteral("Code from the game"), QStringLiteral("CS2 · VALORANT"),
        QStringLiteral("CS2: Settings > Game > Crosshair > Share or import. "
                       "VALORANT: Settings > Crosshair > Copy code. Then paste it in the "
                       "Crosshair tab and press Import."),
        QStringLiteral("Open Crosshair"), QStringLiteral("arrow-right"),
        [this] { OpenSourceTab(0); });

    addSourceCard(
        QStringLiteral("image"),
        QStringLiteral("Custom image"), QStringLiteral("PNG · JPG · BMP · GIF · TIFF"),
        QStringLiteral("Drag an image into the Image tab of the editor, or press "
                       "Browse to pick a file. ReCrosshair uses it as the crosshair."),
        QStringLiteral("Import image"), QStringLiteral("image"),
        [this] { OpenSourceTab(1); });

    layout->addStretch(1);
    return page;
}

QWidget* MainWindow::BuildFooter() {
    auto* footer = new QWidget;
    auto* layout = new QVBoxLayout(footer);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    auto* divider = new QWidget;
    divider->setFixedHeight(1);
    divider->setStyleSheet(QStringLiteral("background: #2C2C30;"));
    layout->addWidget(divider);

    auto* row = new QWidget;
    auto* rowLayout = new QHBoxLayout(row);
    rowLayout->setContentsMargins(26, 8, 26, 10);
    rowLayout->setSpacing(8);
    m_statusDot = new StatusDot;
    m_statusLabel = Label(QStringLiteral("Ready."), kMuted, 9);
    rowLayout->addWidget(m_statusDot, 0, Qt::AlignVCenter);
    rowLayout->addWidget(m_statusLabel, 1);
    rowLayout->addWidget(Label(QStringLiteral("X hides the app to the tray"), kFaint, 8), 0,
                         Qt::AlignVCenter);
    auto* credit = new TextLink(QStringLiteral("AntiQu4t0 · GitHub"));
    connect(credit, &QAbstractButton::clicked, this, [] { OpenUrl(L"https://github.com/AntiQu4t0"); });
    rowLayout->addWidget(credit, 0, Qt::AlignVCenter);
    layout->addWidget(row);
    return footer;
}

// ---------------------------------------------------------------------------
// Navigazione e stato dei controlli
// ---------------------------------------------------------------------------

void MainWindow::SelectPage(int index, bool animate) {
    if (!m_pages) {
        return;
    }
    index = std::clamp(index, 0, m_pages->count() - 1);
    const bool changed = index != m_pages->currentIndex();
    m_pages->setCurrentIndex(index);
    for (int i = 0; i < 4; ++i) {
        if (m_nav[i]) {
            m_nav[i]->setActive(i == index);
        }
    }
    static const char* const kTitles[4] = {"Crosshair", "Library", "Overlay",
                                           "Where to import from"};
    static const char* const kSubtitles[4] = {
        "Pick a code or an image, then adjust the look.",
        "Your saved crosshairs, ready to load.",
        "Choose how to show the crosshair over the game.",
        "Sources for copying codes and importing images.",
    };
    if (m_pageTitle) {
        m_pageTitle->setText(QString::fromUtf8(kTitles[index]));
    }
    if (m_pageSubtitle) {
        m_pageSubtitle->setText(QString::fromUtf8(kSubtitles[index]));
    }
    if (m_saveButton) {
        m_saveButton->setVisible(index == 0);
    }
    if (animate && changed) {
        QWidget* page = m_pages->currentWidget();
        if (page) {
            auto* effect = new QGraphicsOpacityEffect(page);
            page->setGraphicsEffect(effect);
            auto* fade = new QPropertyAnimation(effect, "opacity", this);
            fade->setDuration(170);
            fade->setStartValue(0.0);
            fade->setEndValue(1.0);
            fade->setEasingCurve(QEasingCurve::OutCubic);
            connect(fade, &QPropertyAnimation::finished, this,
                    [page] { page->setGraphicsEffect(nullptr); });
            fade->start(QAbstractAnimation::DeleteWhenStopped);
        }
    }
}

void MainWindow::selectTab(int index) {
    SelectPage(index);
}

void MainWindow::OpenSourceTab(int source) {
    SelectPage(0);
    if (m_sourceTabs) {
        const QSignalBlocker blocker(m_sourceTabs);
        m_sourceTabs->setCurrentIndex(source == 0 ? 0 : 1, false);
    }
    m_config.source = source == 0 ? mirino::kSourceCode : mirino::kSourceImage;
    if (m_config.source == mirino::kSourceImage) {
        EnsureImageLoaded();
    }
    UpdateSourceRows();
    SetImportStatus(source == 0 ? QStringLiteral("Ready. Paste a code and press Import.")
                                : QStringLiteral("Drag an image or press Browse."),
                    kMuted);
    ConfigChanged();
}

void MainWindow::selectMode(int index) {
    SetOverlayMode(index == 0 ? 0 : 1, false);
}

void MainWindow::SetOverlayMode(int index, bool announce) {
    index = std::clamp(index, 0, 1);
    m_config.overlayMode = index == 0 ? mirino::kOverlayExternal : mirino::kOverlayInjected;
    if (m_modeTiles[0]) {
        m_modeTiles[0]->setOn(index == 0);
    }
    if (m_modeTiles[1]) {
        m_modeTiles[1]->setOn(index == 1);
    }
    // The injected overlay needs a DLL in the game process before it can be turned on.
    if (index == 1 && !m_injected && m_active) {
        m_active = false;
    }
    UpdateModeVisibility();
    ApplyOverlayStateUi();
    UpdateOverlay();
    ScheduleSave();
    if (!announce) {
        return;
    }
    if (m_config.overlayMode == mirino::kOverlayInjected) {
        std::wstring antiCheat;
        if (mirino::FindRunningAntiCheat(&antiCheat)) {
            SetStatus(QStringLiteral("Anti-cheat detected (%1): injection is blocked.")
                          .arg(QString::fromStdWString(antiCheat)),
                      kInk);
        } else if (!m_injected) {
            SetStatus(QStringLiteral("Injected mode: inject into a process first."), kMuted);
        } else {
            SetStatus(QStringLiteral("Injected mode: overlay is injected."), kMuted);
        }
    } else {
        SetStatus(QStringLiteral("External overlay: it does not inject anything into the game."),
                  kMuted);
    }
}

void MainWindow::ApplyOverlayStateUi() {
    const bool injectedMode = m_config.overlayMode == mirino::kOverlayInjected;
    const bool canToggle = m_active || !injectedMode || m_injected;
    const QString overlayText = m_active ? QStringLiteral("Deactivate overlay")
                                         : QStringLiteral("Activate overlay");
    const GlowButton::Kind kind = m_active ? GlowButton::Secondary : GlowButton::Primary;
    if (m_toggleButton) {
        m_toggleButton->setText(overlayText);
        m_toggleButton->setKind(kind);
        m_toggleButton->setEnabled(canToggle);
        m_toggleButton->setToolTip(injectedMode && !m_injected
                                       ? QStringLiteral("Inject into a process first.")
                                       : QString());
    }
    if (m_toggleHint) {
        m_toggleHint->setVisible(injectedMode && !m_injected);
    }
    if (m_sideState) {
        m_sideState->setText(m_active ? QStringLiteral("On") : QStringLiteral("Off"));
    }
    if (m_sideDot) {
        m_sideDot->setColor(m_active ? kInk : kFaint, m_active);
    }
    if (m_trayToggle) {
        m_trayToggle->setText(m_active ? QStringLiteral("Turn crosshair off")
                                       : QStringLiteral("Turn crosshair on"));
        m_trayToggle->setEnabled(canToggle);
        const QSignalBlocker blocker(m_trayToggle);
        m_trayToggle->setChecked(m_active);
    }
    if (m_tray) {
        m_tray->setToolTip(m_active ? QStringLiteral("ReCrosshair — crosshair on")
                                    : QStringLiteral("ReCrosshair — crosshair off"));
    }
}

void MainWindow::UpdateSourceRows() {
    const bool code = m_config.source == mirino::kSourceCode;
    if (m_codeRow) {
        m_codeRow->setVisible(code);
    }
    if (m_codeHintRow) {
        m_codeHintRow->setVisible(code);
    }
    if (m_dropZone) {
        m_dropZone->setVisible(!code);
    }
}

void MainWindow::ApplyConfigToControls() {
    if (m_codeEdit) {
        m_codeEdit->setText(m_codeText);
    }
    if (m_dropZone) {
        const std::wstring path = mirino::GetImagePath(m_config);
        m_dropZone->setFileName(path.empty()
                                    ? QString()
                                    : QFileInfo(QString::fromStdWString(path)).fileName());
    }
    for (int i = 0; i < 9; ++i) {
        if (!m_sliders[i]) {
            continue;
        }
        const int raw = SliderRawFromConfig(i);
        m_sliders[i]->setValue(raw);
        if (m_sliderValues[i]) {
            m_sliderValues[i]->setText(FormatSlider(i, raw));
        }
    }
    if (m_shapeCombo) {
        const QSignalBlocker blocker(m_shapeCombo);
        m_shapeCombo->setCurrentIndex(std::clamp(m_config.shape, 0, 4));
    }
    if (m_sourceTabs) {
        const QSignalBlocker blocker(m_sourceTabs);
        m_sourceTabs->setCurrentIndex(m_config.source == mirino::kSourceCode ? 0 : 1, false);
    }
    UpdateSourceRows();
    if (m_importLabel && m_importLabel->text().isEmpty()) {
        SetImportStatus(m_config.source == mirino::kSourceCode
                            ? QStringLiteral("Ready. Paste a code and press Import.")
                            : QStringLiteral("Drag an image or press Browse."),
                        kMuted);
    }
    if (m_modeTiles[0]) {
        m_modeTiles[0]->setOn(m_config.overlayMode == mirino::kOverlayExternal);
    }
    if (m_modeTiles[1]) {
        m_modeTiles[1]->setOn(m_config.overlayMode == mirino::kOverlayInjected);
    }
    UpdateModeVisibility();
    if (m_tStyleSwitch) {
        m_tStyleSwitch->setChecked(m_config.tStyle != 0);
    }
    if (m_outerSwitch) {
        m_outerSwitch->setChecked(m_config.outer.enabled != 0);
    }
    if (m_scaleSwitch) {
        m_scaleSwitch->setChecked(m_config.resolutionMode == mirino::kScaleWithHeight);
    }
    if (m_colorButton) {
        m_colorButton->setSwatch(QColor(mirino::ColorR(m_config.color),
                                        mirino::ColorG(m_config.color),
                                        mirino::ColorB(m_config.color)));
    }
    if (m_outlineColorButton) {
        m_outlineColorButton->setSwatch(QColor(mirino::ColorR(m_config.outlineColor),
                                               mirino::ColorG(m_config.outlineColor),
                                               mirino::ColorB(m_config.outlineColor)));
    }
}

// ---------------------------------------------------------------------------
// Trascinamento di immagini sulla finestra
// ---------------------------------------------------------------------------

void MainWindow::dragEnterEvent(QDragEnterEvent* event) {
    QString path;
    if (FirstImagePathFromMime(event->mimeData(), &path)) {
        event->acceptProposedAction();
    } else {
        event->ignore();
    }
}

void MainWindow::dropEvent(QDropEvent* event) {
    QString path;
    if (FirstImagePathFromMime(event->mimeData(), &path)) {
        event->acceptProposedAction();
        ImportImagePath(path);
    } else {
        event->ignore();
    }
}
