// Interfaccia Qt di ReCrosshair: finestra senza cornice, tema scuro e widget
// disegnati a mano con animazioni brevi. La logica (overlay, iniezione,
// impostazioni, aggiornamenti) è la stessa della versione Win32.

#include "app/external_overlay.h"
#include "app/injector.h"
#include "app/updater.h"
#include "common/codes.h"
#include "common/config.h"
#include "common/raster.h"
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
#include <shellapi.h>
#include <shlobj.h>

#include <QAbstractAnimation>
#include <QAbstractButton>
#include <QAction>
#include <QCloseEvent>
#include <QApplication>
#include <QComboBox>
#include <QColorDialog>
#include <QCursor>
#include <QFileDialog>
#include <QFileInfo>
#include <QFont>
#include <QGraphicsDropShadowEffect>
#include <QGraphicsOpacityEffect>
#include <QHBoxLayout>
#include <QIcon>
#include <QImage>
#include <QKeyEvent>
#include <QLabel>
#include <QMainWindow>
#include <QLineEdit>
#include <QLinearGradient>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QPropertyAnimation>
#include <QRadialGradient>
#include <QResizeEvent>
#include <QSettings>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QSystemTrayIcon>
#include <QTimer>
#include <QVBoxLayout>
#include <QVariantAnimation>
#include <QWheelEvent>
#include <QWindow>

#include <algorithm>
#include <cmath>
#include <functional>
#include <string>
#include <thread>
#include <vector>

namespace {

// ---------------------------------------------------------------------------
// Tema
// ---------------------------------------------------------------------------

const QColor kBg(7, 10, 14);
const QColor kPanel(14, 20, 28);
const QColor kPanelRaised(20, 28, 38);
const QColor kInput(9, 13, 19);
const QColor kBorder(38, 51, 66);
const QColor kBorderSoft(26, 35, 46);
const QColor kText(234, 241, 249);
const QColor kMuted(136, 152, 170);
const QColor kAccent(92, 242, 200);
const QColor kAccentInk(6, 24, 18);
const QColor kError(255, 122, 133);
const QColor kGrid(20, 29, 40);
const QColor kGuide(40, 54, 70);


QColor Mix(const QColor& a, const QColor& b, qreal t) {
    const qreal k = std::clamp(t, 0.0, 1.0);
    return QColor(int(std::lround(a.red() + (b.red() - a.red()) * k)),
                  int(std::lround(a.green() + (b.green() - a.green()) * k)),
                  int(std::lround(a.blue() + (b.blue() - a.blue()) * k)),
                  int(std::lround(a.alpha() + (b.alpha() - a.alpha()) * k)));
}

void RunAnim(QVariantAnimation*& anim, QObject* owner, qreal from, qreal to, int ms,
             std::function<void(qreal)> apply) {
    if (anim) {
        anim->stop();
        anim->deleteLater();
    }
    anim = new QVariantAnimation(owner);
    anim->setStartValue(from);
    anim->setEndValue(to);
    anim->setDuration(ms);
    anim->setEasingCurve(QEasingCurve::OutCubic);
    QObject::connect(anim, &QVariantAnimation::valueChanged, owner,
                     [apply](const QVariant& value) { apply(value.toReal()); });
    anim->start();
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

QImage ToQImage(const mirino::Bitmap& bitmap) {
    if (bitmap.Empty()) {
        return {};
    }
    const QImage view(reinterpret_cast<const uchar*>(bitmap.pixels.data()), bitmap.width,
                      bitmap.height, bitmap.width * 4, QImage::Format_ARGB32_Premultiplied);
    return view.copy();
}

QString FormatSlider(int index, int raw) {
    if (index == 5 || index == 8) {
        return QStringLiteral("%1%").arg(raw);
    }
    return QStringLiteral("%1 px").arg(raw / 10.0, 0, 'f', 1);
}

QString SettingsPath() {
    PWSTR roaming = nullptr;
    std::wstring directory;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_RoamingAppData, KF_FLAG_CREATE, nullptr,
                                       &roaming))) {
        directory.assign(roaming);
    }
    if (roaming) {
        CoTaskMemFree(roaming);
    }
    if (directory.empty()) {
        return {};
    }
    const std::wstring path = directory + L"\\ReCrosshair";
    CreateDirectoryW(path.c_str(), nullptr);
    return QString::fromStdWString(path + L"\\settings.ini");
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

std::wstring HookDllPath() {
    const std::wstring local = ExeDirectory() + L"\\ReCrosshairHook.dll";
    if (GetFileAttributesW(local.c_str()) != INVALID_FILE_ATTRIBUTES) {
        return local;
    }
    static const std::wstring extracted = ExtractEmbeddedHook();
    return extracted;
}

std::wstring FileNameOf(const std::wstring& path) {
    const size_t slash = path.find_last_of(L"\\/");
    return slash == std::wstring::npos ? path : path.substr(slash + 1);
}

// ---------------------------------------------------------------------------
// Widget: cornice e schede
// ---------------------------------------------------------------------------

class Frame : public QWidget {
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const QRectF box = rect().adjusted(0.5, 0.5, -0.5, -0.5);
        QLinearGradient gradient(box.topLeft(), box.bottomRight());
        gradient.setColorAt(0.0, QColor(13, 19, 27));
        gradient.setColorAt(0.55, QColor(8, 12, 17));
        gradient.setColorAt(1.0, QColor(6, 9, 13));
        QPainterPath path;
        path.addRoundedRect(box, 18, 18);
        painter.fillPath(path, gradient);
        painter.setPen(QPen(QColor(30, 41, 54), 1.0));
        painter.drawPath(path);
    }
};

class Card : public QWidget {
public:
    explicit Card(QWidget* parent = nullptr) : QWidget(parent) {
        m_layout = new QVBoxLayout(this);
        m_layout->setContentsMargins(14, 10, 14, 10);
        m_layout->setSpacing(6);
    }

    QVBoxLayout* body() const { return m_layout; }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const QRectF box = rect().adjusted(0.5, 0.5, -0.5, -0.5);
        painter.setPen(QPen(QColor(27, 37, 48), 1.0));
        painter.setBrush(QColor(14, 20, 28));
        painter.drawRoundedRect(box, 14, 14);
    }

private:
    QVBoxLayout* m_layout;
};

// ---------------------------------------------------------------------------
// Widget: bottone con animazione
// ---------------------------------------------------------------------------

class GlowButton : public QAbstractButton {
    Q_OBJECT
public:
    enum Kind { Primary, Secondary };

    explicit GlowButton(const QString& text, Kind kind = Secondary, QWidget* parent = nullptr)
        : QAbstractButton(parent), m_kind(kind) {
        setText(text);
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::StrongFocus);
        setMinimumHeight(34);
    }

    void setKind(Kind kind) {
        m_kind = kind;
        update();
    }

    void setSwatch(const QColor& color) {
        m_swatch = color;
        m_hasSwatch = color.isValid();
        update();
    }

    QSize sizeHint() const override {
        const QFontMetrics metrics(font());
        return QSize(metrics.horizontalAdvance(text()) + (m_hasSwatch ? 62 : 34), 34);
    }

protected:
    void enterEvent(QEnterEvent*) override {
        RunAnim(m_hoverAnim, this, m_hover, 1.0, 150, [this](qreal v) {
            m_hover = v;
            update();
        });
    }

    void leaveEvent(QEvent*) override {
        RunAnim(m_hoverAnim, this, m_hover, 0.0, 180, [this](qreal v) {
            m_hover = v;
            update();
        });
    }

    void paintEvent(QPaintEvent*) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);

        const bool enabled = isEnabled();
        const qreal hot = enabled ? m_hover : 0.0;
        QColor fill;
        QColor border;
        QColor textColor;

        if (!enabled) {
            fill = kPanel;
            border = kBorderSoft;
            textColor = QColor(84, 96, 112);
        } else if (m_kind == Primary) {
            fill = Mix(kAccent, QColor(134, 252, 220), hot);
            if (isDown()) {
                fill = Mix(fill, QColor(58, 196, 164), 0.35);
            }
            border = Qt::transparent;
            textColor = kAccentInk;
        } else {
            fill = Mix(kPanelRaised, QColor(31, 44, 59), hot);
            border = Mix(kBorderSoft, kBorder, hot);
            if (isDown()) {
                fill = Mix(fill, kBg, 0.2);
            }
            textColor = kText;
        }

        const QRectF box = rect().adjusted(0.5, 0.5, -0.5, -0.5);
        painter.setPen(border.alpha() ? QPen(border, 1.0) : QPen(Qt::NoPen));
        painter.setBrush(fill);
        painter.drawRoundedRect(box, 10, 10);

        if (hasFocus()) {
            painter.setBrush(Qt::NoBrush);
            painter.setPen(QPen(QColor(kAccent.red(), kAccent.green(), kAccent.blue(), 120), 1.0,
                                Qt::DashLine));
            painter.drawRoundedRect(box.adjusted(3, 3, -3, -3), 8, 8);
        }

        QRectF textRect = rect();
        if (m_hasSwatch) {
            const QRectF swatch(box.left() + 10, box.center().y() - 8, 16, 16);
            painter.setPen(QPen(QColor(0, 0, 0, 90), 1.0));
            painter.setBrush(m_swatch);
            painter.drawRoundedRect(swatch, 5, 5);
            textRect.setLeft(swatch.right() + 8);
        }

        QFont f = font();
        f.setWeight(QFont::DemiBold);
        painter.setFont(f);
        painter.setPen(textColor);
        painter.drawText(textRect, Qt::AlignCenter, text());
    }

private:
    Kind m_kind;
    QColor m_swatch;
    bool m_hasSwatch = false;
    qreal m_hover = 0.0;
    QVariantAnimation* m_hoverAnim = nullptr;
};

// ---------------------------------------------------------------------------
// Widget: switch animato
// ---------------------------------------------------------------------------

class ToggleSwitch : public QAbstractButton {
    Q_OBJECT
public:
    explicit ToggleSwitch(const QString& text, QWidget* parent = nullptr)
        : QAbstractButton(parent) {
        setText(text);
        setCheckable(true);
        setCursor(Qt::PointingHandCursor);
        setMinimumHeight(24);
        connect(this, &QAbstractButton::toggled, this, [this](bool on) {
            RunAnim(m_knobAnim, this, m_knob, on ? 1.0 : 0.0, 190, [this](qreal v) {
                m_knob = v;
                update();
            });
        });
    }

    QSize sizeHint() const override {
        const QFontMetrics metrics(font());
        return QSize(metrics.horizontalAdvance(text()) + 48, 24);
    }

protected:
    void enterEvent(QEnterEvent*) override {
        RunAnim(m_hoverAnim, this, m_hover, 1.0, 150, [this](qreal v) {
            m_hover = v;
            update();
        });
    }

    void leaveEvent(QEvent*) override {
        RunAnim(m_hoverAnim, this, m_hover, 0.0, 180, [this](qreal v) {
            m_hover = v;
            update();
        });
    }

    void paintEvent(QPaintEvent*) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const qreal box = 18.0;
        const QRectF track(0.5, (height() - box) / 2.0 + 0.5, box + 16, box - 1);
        painter.setPen(QPen(Mix(kBorder, kAccent, m_knob), 1.0));
        painter.setBrush(Mix(Mix(kInput, kBorder, m_hover * 0.5),
                             Mix(kAccent, QColor(134, 252, 220), m_hover), m_knob));
        painter.drawRoundedRect(track, track.height() / 2.0, track.height() / 2.0);

        const qreal knobX = track.left() + 2.0 + (track.width() - box + 2.0) * m_knob;
        const QRectF knob(knobX, track.top() + 1.5, box - 5.0, box - 5.0);
        painter.setPen(Qt::NoPen);
        painter.setBrush(Mix(kMuted, kAccentInk, m_knob));
        painter.drawEllipse(knob);

        painter.setFont(font());
        painter.setPen(Mix(kText, kAccent, m_hover * 0.6));
        const QRectF label(track.right() + 10, 0, width() - track.right() - 10, height());
        painter.drawText(label, Qt::AlignLeft | Qt::AlignVCenter, text());
    }

private:
    qreal m_knob = 0.0;
    qreal m_hover = 0.0;
    QVariantAnimation* m_knobAnim = nullptr;
    QVariantAnimation* m_hoverAnim = nullptr;
};

// ---------------------------------------------------------------------------
// Widget: slider animato
// ---------------------------------------------------------------------------

class SmoothSlider : public QWidget {
    Q_OBJECT
public:
    explicit SmoothSlider(QWidget* parent = nullptr) : QWidget(parent) {
        setMinimumHeight(26);
        setFocusPolicy(Qt::StrongFocus);
        setCursor(Qt::PointingHandCursor);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    }

    void setRange(int minimum, int maximum) {
        m_minimum = minimum;
        m_maximum = std::max(minimum + 1, maximum);
        setValue(m_value);
    }

    int value() const { return m_value; }

    void setValue(int value) {
        const int clamped = std::clamp(value, m_minimum, m_maximum);
        if (clamped == m_value) {
            return;
        }
        m_value = clamped;
        update();
    }

signals:
    void valueChanged(int value);

protected:
    void enterEvent(QEnterEvent*) override {
        RunAnim(m_hoverAnim, this, m_hover, 1.0, 140, [this](qreal v) {
            m_hover = v;
            update();
        });
    }

    void leaveEvent(QEvent*) override {
        RunAnim(m_hoverAnim, this, m_hover, 0.0, 180, [this](qreal v) {
            m_hover = v;
            update();
        });
    }

    void paintEvent(QPaintEvent*) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const qreal padding = 10.0;
        const qreal trackHeight = 5.0;
        const qreal left = padding;
        const qreal right = width() - padding;
        const qreal centerY = height() / 2.0;
        const QRectF track(left, centerY - trackHeight / 2.0, right - left, trackHeight);

        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(32, 43, 56));
        painter.drawRoundedRect(track, trackHeight / 2.0, trackHeight / 2.0);

        const qreal ratio = qreal(m_value - m_minimum) / qreal(m_maximum - m_minimum);
        const qreal x = left + (right - left) * ratio;
        if (x > left + 1) {
            const QRectF filled(track.left(), track.top(), x - track.left(), track.height());
            QLinearGradient gradient(filled.left(), 0, filled.right(), 0);
            gradient.setColorAt(0.0, QColor(64, 210, 172));
            gradient.setColorAt(1.0, Mix(kAccent, QColor(134, 252, 220), m_hover));
            painter.setBrush(gradient);
            painter.drawRoundedRect(filled, trackHeight / 2.0, trackHeight / 2.0);
        }

        const qreal radius = 6.0 + 2.0 * m_hover;
        painter.setBrush(Mix(kAccent, QColor(160, 255, 230), m_hover));
        painter.drawEllipse(QPointF(x, centerY), radius, radius);
        painter.setBrush(kPanel);
        painter.drawEllipse(QPointF(x, centerY), 2.2, 2.2);

        if (hasFocus()) {
            painter.setBrush(Qt::NoBrush);
            painter.setPen(QPen(QColor(92, 242, 200, 110), 1.0));
            painter.drawEllipse(QPointF(x, centerY), radius + 4.0, radius + 4.0);
        }
    }

    void mousePressEvent(QMouseEvent* event) override {
        setFocus();
        m_dragging = true;
        ApplyMouse(event->position().x());
    }

    void mouseMoveEvent(QMouseEvent* event) override {
        if (m_dragging) {
            ApplyMouse(event->position().x());
        }
    }

    void mouseReleaseEvent(QMouseEvent* event) override {
        if (m_dragging) {
            ApplyMouse(event->position().x());
            m_dragging = false;
        }
    }

    void wheelEvent(QWheelEvent* event) override {
        const int step = (event->modifiers() & Qt::ShiftModifier) ? 10 : 1;
        SetAndNotify(m_value + (event->angleDelta().y() > 0 ? step : -step));
    }

    void keyPressEvent(QKeyEvent* event) override {
        const int step = (event->modifiers() & Qt::ShiftModifier) ? 10 : 1;
        switch (event->key()) {
            case Qt::Key_Left:
            case Qt::Key_Down:
                SetAndNotify(m_value - step);
                break;
            case Qt::Key_Right:
            case Qt::Key_Up:
                SetAndNotify(m_value + step);
                break;
            case Qt::Key_Home:
                SetAndNotify(m_minimum);
                break;
            case Qt::Key_End:
                SetAndNotify(m_maximum);
                break;
            default:
                QWidget::keyPressEvent(event);
                break;
        }
    }

private:
    void ApplyMouse(qreal mouseX) {
        const qreal left = 10.0;
        const qreal right = std::max<qreal>(left + 1, width() - 10.0);
        const qreal clamped = std::clamp(mouseX, left, right);
        const int raw = m_minimum + int(std::lround((m_maximum - m_minimum) *
                                                    (clamped - left) / (right - left)));
        SetAndNotify(raw);
    }

    void SetAndNotify(int value) {
        const int clamped = std::clamp(value, m_minimum, m_maximum);
        if (clamped == m_value) {
            return;
        }
        m_value = clamped;
        update();
        emit valueChanged(m_value);
    }

    int m_minimum = 0;
    int m_maximum = 100;
    int m_value = 0;
    bool m_dragging = false;
    qreal m_hover = 0.0;
    QVariantAnimation* m_hoverAnim = nullptr;
};

// ---------------------------------------------------------------------------
// Widget: schede segmentate con indicatore animato
// ---------------------------------------------------------------------------

class SegmentedTabs : public QWidget {
    Q_OBJECT
    Q_PROPERTY(qreal indicator READ indicator WRITE setIndicator)

public:
    explicit SegmentedTabs(const QStringList& items, int height = 38, QWidget* parent = nullptr)
        : QWidget(parent), m_items(items) {
        setFixedHeight(height);
        setCursor(Qt::PointingHandCursor);
        m_anim = new QPropertyAnimation(this, "indicator", this);
        m_anim->setDuration(260);
        m_anim->setEasingCurve(QEasingCurve::OutCubic);
    }

    int currentIndex() const { return m_current; }

    qreal indicator() const { return m_indicator; }

    void setIndicator(qreal value) {
        m_indicator = value;
        update();
    }

    void setCurrentIndex(int index, bool animate = true) {
        index = std::clamp(index, 0, int(m_items.size()) - 1);
        if (index == m_current) {
            return;
        }
        m_current = index;
        if (animate) {
            m_anim->stop();
            m_anim->setStartValue(m_indicator);
            m_anim->setEndValue(qreal(index));
            m_anim->start();
        } else {
            setIndicator(qreal(index));
        }
        emit currentChanged(index);
    }

signals:
    void currentChanged(int index);

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const QRectF box = rect().adjusted(0.5, 0.5, -0.5, -0.5);
        painter.setPen(QPen(kBorderSoft, 1.0));
        painter.setBrush(kPanel);
        painter.drawRoundedRect(box, 11, 11);

        const qreal gap = 4.0;
        const qreal segment = (box.width() - gap * 2) / qreal(m_items.size());
        const QRectF pill(box.left() + gap + m_indicator * segment, box.top() + gap,
                          segment - gap, box.height() - gap * 2);
        painter.setPen(Qt::NoPen);
        painter.setBrush(kAccent);
        painter.drawRoundedRect(pill, 8, 8);

        QFont f = font();
        f.setWeight(QFont::DemiBold);
        painter.setFont(f);
        for (int i = 0; i < m_items.size(); ++i) {
            const QRectF item(box.left() + gap + i * segment, box.top(), segment - gap,
                              box.height());
            const qreal selected = 1.0 - std::min<qreal>(1.0, std::fabs(m_indicator - i));
            painter.setPen(Mix(kMuted, kAccentInk, selected));
            painter.drawText(item, Qt::AlignCenter, m_items[i]);
        }
    }

    void mousePressEvent(QMouseEvent* event) override {
        const qreal segment = (width() - 8.0) / qreal(std::max(1, int(m_items.size())));
        const int index =
            std::clamp(int(event->position().x() / segment), 0, int(m_items.size()) - 1);
        setCurrentIndex(index);
    }

private:
    QStringList m_items;
    int m_current = 0;
    qreal m_indicator = 0.0;
    QPropertyAnimation* m_anim = nullptr;
};

// ---------------------------------------------------------------------------
// Widget: anteprima
// ---------------------------------------------------------------------------

class PreviewPanel : public QWidget {
public:
    explicit PreviewPanel(QWidget* parent = nullptr) : QWidget(parent) {
        setMinimumWidth(420);
        m_zoomTabs = new SegmentedTabs(
            {QStringLiteral("1:1"), QStringLiteral("2×"), QStringLiteral("4×")}, 24, this);
        m_zoomTabs->setFixedWidth(132);
        QFont zoomFont = m_zoomTabs->font();
        zoomFont.setPointSizeF(zoomFont.pointSizeF() - 1.5);
        m_zoomTabs->setFont(zoomFont);
        connect(m_zoomTabs, &SegmentedTabs::currentChanged, this, [this](int index) {
            m_zoom = 1 << index;
            update();
        });
        m_fade = new QVariantAnimation(this);
        m_fade->setDuration(220);
        m_fade->setStartValue(0.35);
        m_fade->setEndValue(1.0);
        m_fade->setEasingCurve(QEasingCurve::OutCubic);
        connect(m_fade, &QVariantAnimation::valueChanged, this, [this](const QVariant& v) {
            m_opacity = v.toReal();
            update();
        });
    }

    void setImage(const QImage& image) {
        m_image = image;
        m_fade->stop();
        m_fade->start();
        update();
    }

    void setDescription(const QString& text) {
        m_description = text;
        update();
    }

    void setEmptyText(const QString& text) {
        m_empty = text;
        update();
    }

    void setReference(const QString& text) {
        m_reference = text;
        update();
    }

protected:
    void resizeEvent(QResizeEvent*) override {
        if (m_zoomTabs) {
            m_zoomTabs->move(width() - 22 - m_zoomTabs->width(), 12);
        }
    }

    void paintEvent(QPaintEvent*) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const QRectF panel = rect().adjusted(0.5, 0.5, -0.5, -0.5);

        painter.setPen(QPen(kBorderSoft, 1.0));
        painter.setBrush(QColor(4, 7, 11));
        painter.drawRoundedRect(panel, 18, 18);

        painter.save();
        QPainterPath clip;
        clip.addRoundedRect(panel.adjusted(1, 1, -1, -1), 17, 17);
        painter.setClipPath(clip);

        const QPointF center(panel.center().x(), panel.center().y() + 8.0);
        painter.setPen(QPen(kGrid, 1.0));
        for (int i = -8; i <= 8; ++i) {
            if (i == 0) {
                continue;
            }
            const qreal x = center.x() + i * 48.0;
            painter.drawLine(QPointF(x, panel.top()), QPointF(x, panel.bottom()));
            const qreal y = center.y() + i * 48.0;
            painter.drawLine(QPointF(panel.left(), y), QPointF(panel.right(), y));
        }

        painter.setPen(QPen(kGuide, 1.0));
        painter.drawLine(QPointF(panel.left(), center.y()), QPointF(panel.right(), center.y()));
        painter.drawLine(QPointF(center.x(), panel.top()), QPointF(center.x(), panel.bottom()));

        painter.setPen(QPen(kAccent, 1.0));
        painter.drawLine(QPointF(center.x() - 14, center.y()),
                         QPointF(center.x() + 14, center.y()));
        painter.drawLine(QPointF(center.x(), center.y() - 14),
                         QPointF(center.x(), center.y() + 14));

        if (!m_image.isNull()) {
            const QSizeF available(panel.width() - 80, panel.height() - 150);
            QSizeF target = QSizeF(m_image.size()) * qreal(m_zoom);
            if (target.width() > available.width() || target.height() > available.height()) {
                target = target.scaled(available, Qt::KeepAspectRatio);
            }
            const QRectF targetRect(center.x() - target.width() / 2.0,
                                    center.y() - target.height() / 2.0, target.width(),
                                    target.height());
            const qreal glowRadius = std::max(target.width(), target.height()) * 0.8;
            QRadialGradient glow(center, glowRadius);
            glow.setColorAt(0.0, QColor(92, 242, 200, 26));
            glow.setColorAt(1.0, QColor(92, 242, 200, 0));
            painter.setPen(Qt::NoPen);
            painter.setBrush(glow);
            painter.drawEllipse(center, glowRadius, glowRadius);
            painter.setOpacity(m_opacity);
            painter.setRenderHint(QPainter::SmoothPixmapTransform);
            painter.drawImage(targetRect, m_image);
            painter.setOpacity(1.0);
        } else {
            painter.setPen(kMuted);
            painter.drawText(panel, Qt::AlignCenter, m_empty);
        }

        QFont captionFont = font();
        captionFont.setPointSizeF(font().pointSizeF() - 0.5);
        captionFont.setLetterSpacing(QFont::AbsoluteSpacing, 0.8);
        painter.setFont(captionFont);
        painter.setPen(kMuted);
        painter.drawText(QRectF(panel.left() + 22, panel.top() + 16, panel.width() - 44, 22),
                         Qt::AlignLeft | Qt::AlignVCenter, QStringLiteral("ANTEPRIMA"));
        painter.setPen(kMuted);
        painter.drawText(QRectF(panel.left() + 22, panel.bottom() - 44, panel.width() - 44, 24),
                         Qt::AlignRight | Qt::AlignVCenter, m_reference);

        painter.setPen(kMuted);
        const QRectF footer(panel.left() + 22, panel.bottom() - 44, panel.width() - 44, 24);
        painter.drawText(footer, Qt::AlignLeft | Qt::AlignVCenter,
                         painter.fontMetrics().elidedText(m_description, Qt::ElideRight,
                                                          int(footer.width())));
        painter.restore();
    }

private:
    QImage m_image;
    QString m_description;
    QString m_empty = QStringLiteral("Nessuna linea attiva");
    QString m_reference;
    qreal m_opacity = 1.0;
    int m_zoom = 1;
    QVariantAnimation* m_fade = nullptr;
    SegmentedTabs* m_zoomTabs = nullptr;
};

// ---------------------------------------------------------------------------
// Widget: icone della barra del titolo
// ---------------------------------------------------------------------------

class IconButton : public QAbstractButton {
    Q_OBJECT
public:
    enum Kind { Minimize, Close };

    explicit IconButton(Kind kind, QWidget* parent = nullptr)
        : QAbstractButton(parent), m_kind(kind) {
        setFixedSize(30, 30);
        setCursor(Qt::PointingHandCursor);
    }

protected:
    void enterEvent(QEnterEvent*) override {
        RunAnim(m_hoverAnim, this, m_hover, 1.0, 130, [this](qreal v) {
            m_hover = v;
            update();
        });
    }

    void leaveEvent(QEvent*) override {
        RunAnim(m_hoverAnim, this, m_hover, 0.0, 160, [this](qreal v) {
            m_hover = v;
            update();
        });
    }

    void paintEvent(QPaintEvent*) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const QColor base = m_kind == Close ? QColor(255, 110, 120) : kMuted;
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(base.red(), base.green(), base.blue(), int(38 * m_hover)));
        painter.drawEllipse(rect().adjusted(3, 3, -3, -3));
        painter.setPen(QPen(Mix(kMuted, base, m_hover), 1.4));
        const QPointF c = QRectF(rect()).center();
        if (m_kind == Minimize) {
            painter.drawLine(QPointF(c.x() - 5, c.y() + 3), QPointF(c.x() + 5, c.y() + 3));
        } else {
            painter.drawLine(QPointF(c.x() - 4.5, c.y() - 4.5), QPointF(c.x() + 4.5, c.y() + 4.5));
            painter.drawLine(QPointF(c.x() + 4.5, c.y() - 4.5), QPointF(c.x() - 4.5, c.y() + 4.5));
        }
    }

private:
    Kind m_kind;
    qreal m_hover = 0.0;
    QVariantAnimation* m_hoverAnim = nullptr;
};

// ---------------------------------------------------------------------------
// Widget: link di testo
// ---------------------------------------------------------------------------

class TextLink : public QAbstractButton {
    Q_OBJECT
public:
    explicit TextLink(const QString& text, QWidget* parent = nullptr) : QAbstractButton(parent) {
        setText(text);
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::NoFocus);
        QFont f = font();
        f.setPointSizeF(7.5);
        setFont(f);
        setFixedHeight(16);
        setMinimumWidth(fontMetrics().horizontalAdvance(text) + 2);
    }

protected:
    void enterEvent(QEnterEvent*) override {
        RunAnim(m_hoverAnim, this, m_hover, 1.0, 130, [this](qreal v) {
            m_hover = v;
            update();
        });
    }

    void leaveEvent(QEvent*) override {
        RunAnim(m_hoverAnim, this, m_hover, 0.0, 160, [this](qreal v) {
            m_hover = v;
            update();
        });
    }

    void paintEvent(QPaintEvent*) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(Mix(kMuted, kAccent, m_hover));
        painter.drawText(rect(), Qt::AlignLeft | Qt::AlignVCenter, text());
        if (m_hover > 0.01) {
            painter.setPen(QPen(Mix(kMuted, kAccent, m_hover), 1.0));
            const int w = fontMetrics().horizontalAdvance(text());
            painter.drawLine(QPointF(0, height() - 2), QPointF(w, height() - 2));
        }
    }

private:
    qreal m_hover = 0.0;
    QVariantAnimation* m_hoverAnim = nullptr;
};

// ---------------------------------------------------------------------------
// Widget: pallino di stato con pulsazione
// ---------------------------------------------------------------------------

class StatusDot : public QWidget {
    Q_OBJECT
    Q_PROPERTY(qreal pulse READ pulse WRITE setPulse)

public:
    explicit StatusDot(QWidget* parent = nullptr) : QWidget(parent) {
        setFixedSize(12, 12);
        m_anim = new QPropertyAnimation(this, "pulse", this);
        m_anim->setDuration(1600);
        m_anim->setStartValue(0.0);
        m_anim->setEndValue(1.0);
        m_anim->setLoopCount(-1);
        m_anim->setEasingCurve(QEasingCurve::InOutSine);
        connect(m_anim, &QPropertyAnimation::valueChanged, this, [this] { update(); });
    }

    void setColor(const QColor& color, bool pulse) {
        m_color = color;
        if (pulse) {
            if (m_anim->state() != QAbstractAnimation::Running) {
                m_anim->start();
            }
        } else {
            m_anim->stop();
            setPulse(0.0);
        }
        update();
    }

    qreal pulse() const { return m_pulse; }

    void setPulse(qreal value) {
        m_pulse = value;
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        QColor glow = m_color;
        glow.setAlphaF(0.20 + 0.25 * (1.0 - m_pulse));
        painter.setPen(Qt::NoPen);
        painter.setBrush(glow);
        painter.drawEllipse(rect());
        painter.setBrush(m_color);
        painter.drawEllipse(QRectF(rect()).center(), 3.2, 3.2);
    }

private:
    QColor m_color = kMuted;
    qreal m_pulse = 0.0;
    QPropertyAnimation* m_anim = nullptr;
};

// ---------------------------------------------------------------------------
// Widget: pillola di stato nell'header
// ---------------------------------------------------------------------------

class StatusPill : public QWidget {
public:
    explicit StatusPill(QWidget* parent = nullptr) : QWidget(parent) {
        setFixedSize(158, 30);
        m_anim = new QVariantAnimation(this);
        m_anim->setDuration(220);
        m_anim->setEasingCurve(QEasingCurve::OutCubic);
        connect(m_anim, &QVariantAnimation::valueChanged, this, [this](const QVariant& v) {
            m_t = v.toReal();
            update();
        });
    }

    void setActive(bool active) {
        m_anim->stop();
        m_anim->setStartValue(m_t);
        m_anim->setEndValue(active ? 1.0 : 0.0);
        m_anim->start();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const QRectF box = rect().adjusted(0.5, 0.5, -0.5, -0.5);
        painter.setPen(QPen(Mix(kBorderSoft, kAccent, m_t), 1.0));
        painter.setBrush(Mix(kPanelRaised, kAccent, m_t));
        painter.drawRoundedRect(box, 15, 15);

        QFont pillFont = font();
        pillFont.setPointSizeF(font().pointSizeF() - 1.5);
        pillFont.setWeight(QFont::DemiBold);
        pillFont.setLetterSpacing(QFont::AbsoluteSpacing, 1.0);
        painter.setFont(pillFont);
        painter.setPen(Mix(kMuted, kAccentInk, m_t));
        painter.drawText(box, Qt::AlignCenter,
                         m_t > 0.5 ? QStringLiteral("CROSSHAIR ATTIVO")
                                   : QStringLiteral("CROSSHAIR SPENTO"));
    }

private:
    qreal m_t = 0.0;
    QVariantAnimation* m_anim = nullptr;
};

// ---------------------------------------------------------------------------
// Widget: area trascinabile dell'header
// ---------------------------------------------------------------------------

class DragArea : public QWidget {
public:
    explicit DragArea(QWidget* parent = nullptr) : QWidget(parent) {}

protected:
    void mousePressEvent(QMouseEvent* event) override {
        if (event->button() == Qt::LeftButton) {
            if (QWindow* handle = window()->windowHandle()) {
                handle->startSystemMove();
            }
        }
    }
};

// ---------------------------------------------------------------------------
// Helper di testo
// ---------------------------------------------------------------------------

QLabel* Label(const QString& text, const QColor& color = kText, int pointSize = 0,
              QFont::Weight weight = QFont::Normal) {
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
    auto* label = Label(text.toUpper(), kAccent, 0, QFont::DemiBold);
    QFont f = label->font();
    f.setPointSizeF(f.pointSizeF() - 1.5);
    f.setLetterSpacing(QFont::AbsoluteSpacing, 1.4);
    label->setFont(f);
    return label;
}

// ---------------------------------------------------------------------------
// Monitor e processi
// ---------------------------------------------------------------------------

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

std::vector<MonitorInfo> EnumerateMonitors() {
    std::vector<MonitorInfo> monitors;
    EnumDisplayMonitors(nullptr, nullptr, MonitorProc, reinterpret_cast<LPARAM>(&monitors));
    return monitors;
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
// Finestra principale
// ---------------------------------------------------------------------------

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

const SliderSpec kSliders[] = {
    {"Lunghezza", 0, 600},     {"Spessore", 5, 200},      {"Distanza", -100, 400},
    {"Punto", 0, 200},         {"Contorno", 0, 60},       {"Opacità", 0, 100},
    {"Offset X", -2000, 2000}, {"Offset Y", -2000, 2000}, {"Scala", 25, 300},
};

const wchar_t* const kOverlayInfo =
    L"OVERLAY ESTERNO (consigliato)\n"
    L"Una finestra trasparente e click-through sta sopra al gioco. Funziona in finestra, "
    L"borderless e nel fullscreen con le \"Ottimizzazioni schermo intero\" di Windows 10/11. "
    L"Non inietta nulla nel gioco.\n\n"
    L"OVERLAY INIETTATO (fullscreen esclusivo)\n"
    L"Una DLL disegna il mirino nel frame del gioco con un hook di DXGI Present (D3D11). "
    L"Serve solo per il vero fullscreen esclusivo. Gli anti-cheat possono rilevarla: "
    L"ReCrosshair blocca l'iniezione se rileva un anti-cheat noto o un gioco protetto.\n\n"
    L"Giochi D3D12/Vulkan: usa l'overlay esterno o il borderless.";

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

private:
    void BuildUi();
    QWidget* BuildHeader();
    QWidget* BuildCrosshairPage();
    QWidget* BuildOverlayPage();
    QWidget* BuildFooter();

    void LoadSettings();
    void SaveSettings() const;
    void ScheduleSave();
    void ApplyConfigToControls();
    void RefreshPreview();
    void EnsureImageLoaded();
    void UpdateOverlay();
    void PublishShared();
    void ToggleOverlay();
    void SetStatus(const QString& text, const QColor& color);
    void SetImportStatus(const QString& text, const QColor& color);
    void ConfigChanged();

    void ImportCode();
    void BrowseImage();
    void PickColor(bool outline);
    void ResetAppearance();
    int SliderRawFromConfig(int index) const;
    void ApplySliderToConfig(int index, int raw);

    void RefreshMonitors();
    void RefreshProcesses();
    void UpdateModeVisibility();
    void InjectSelectedProcess();
    void LaunchAndInject();

    void StartUpdateDownload();
    void OnUpdateChecked(const updater::CheckResult& result);
    void OnUpdateDownloaded(bool ok, const QString& path, const QString& error);
    void ApplyDownloadedUpdate();

    void CreateTray();
    void ShowTrayMenu();

    mirino::CrosshairConfig m_config;
    QString m_codeText;
    QString m_imagePathLoaded;
    FILETIME m_imageTime{};
    mirino::Bitmap m_imageCache;
    bool m_active = false;
    bool m_headless = false;
    bool m_busyUpdate = false;
    bool m_quit = false;
    bool m_closeHintShown = false;
    std::wstring m_updatePath;
    updater::ReleaseInfo m_updateInfo;

    std::vector<MonitorInfo> m_monitors;
    std::vector<ProcessInfo> m_processes;

    QStackedWidget* m_pages = nullptr;
    SegmentedTabs* m_tabs = nullptr;
    SegmentedTabs* m_sourceTabs = nullptr;
    SegmentedTabs* m_modeTabs = nullptr;
    PreviewPanel* m_preview = nullptr;
    QLabel* m_statusLabel = nullptr;
    QLabel* m_importLabel = nullptr;
    StatusDot* m_statusDot = nullptr;
    StatusPill* m_pill = nullptr;
    GlowButton* m_toggleButton = nullptr;
    QComboBox* m_shapeCombo = nullptr;
    QComboBox* m_monitorCombo = nullptr;
    QComboBox* m_processCombo = nullptr;
    QWidget* m_processRow = nullptr;
    QWidget* m_actionsRow = nullptr;
    QLineEdit* m_codeEdit = nullptr;
    QLineEdit* m_imageEdit = nullptr;
    QWidget* m_codeRow = nullptr;
    QWidget* m_imageRow = nullptr;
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

MainWindow::MainWindow(bool headless, QWidget* parent)
    : QMainWindow(parent), m_headless(headless) {
    setWindowTitle(QStringLiteral("ReCrosshair"));
    setWindowIcon(AppIcon());
    setWindowFlags(Qt::Window | Qt::FramelessWindowHint);
    setAttribute(Qt::WA_TranslucentBackground);
    setMinimumSize(1180, 880);
    resize(1180, 880);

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
    outer->setContentsMargins(16, 16, 16, 16);

    auto* frame = new Frame;
    auto* shadow = new QGraphicsDropShadowEffect(frame);
    shadow->setBlurRadius(42);
    shadow->setOffset(0, 12);
    shadow->setColor(QColor(0, 0, 0, 170));
    frame->setGraphicsEffect(shadow);
    outer->addWidget(frame);

    auto* layout = new QVBoxLayout(frame);
    layout->setContentsMargins(24, 16, 24, 14);
    layout->setSpacing(12);

    layout->addWidget(BuildHeader());

    auto* body = new QWidget;
    auto* bodyLayout = new QHBoxLayout(body);
    bodyLayout->setContentsMargins(0, 0, 0, 0);
    bodyLayout->setSpacing(20);

    m_preview = new PreviewPanel;
    bodyLayout->addWidget(m_preview, 1);

    auto* right = new QWidget;
    right->setFixedWidth(520);
    auto* rightLayout = new QVBoxLayout(right);
    rightLayout->setContentsMargins(0, 0, 0, 0);
    rightLayout->setSpacing(12);

    m_tabs = new SegmentedTabs({QStringLiteral("Crosshair"), QStringLiteral("Overlay")});
    connect(m_tabs, &SegmentedTabs::currentChanged, this, [this](int index) {
        m_pages->setCurrentIndex(index);
        QWidget* page = m_pages->currentWidget();
        if (!page) {
            return;
        }
        auto* effect = new QGraphicsOpacityEffect(page);
        page->setGraphicsEffect(effect);
        auto* fade = new QPropertyAnimation(effect, "opacity", this);
        fade->setDuration(180);
        fade->setStartValue(0.0);
        fade->setEndValue(1.0);
        fade->setEasingCurve(QEasingCurve::OutCubic);
        connect(fade, &QPropertyAnimation::finished, this, [page] {
            page->setGraphicsEffect(nullptr);
        });
        fade->start(QAbstractAnimation::DeleteWhenStopped);
    });
    rightLayout->addWidget(m_tabs);

    m_pages = new QStackedWidget;
    m_pages->addWidget(BuildCrosshairPage());
    m_pages->addWidget(BuildOverlayPage());
    rightLayout->addWidget(m_pages, 1);

    bodyLayout->addWidget(right);
    layout->addWidget(body, 1);
    layout->addWidget(BuildFooter());

    setCentralWidget(container);
}

QWidget* MainWindow::BuildHeader() {
    auto* header = new DragArea;
    header->setFixedHeight(56);
    auto* layout = new QHBoxLayout(header);
    layout->setContentsMargins(0, 4, 0, 4);
    layout->setSpacing(12);

    auto* brandBox = new QWidget;
    brandBox->setAttribute(Qt::WA_TransparentForMouseEvents);
    auto* brandLayout = new QVBoxLayout(brandBox);
    brandLayout->setContentsMargins(0, 0, 0, 0);
    brandLayout->setSpacing(0);
    auto* brand = Label(QStringLiteral("ReCrosshair"), kText, 17, QFont::Bold);
    auto* subtitle = Label(QStringLiteral("OVERLAY CROSSHAIR"), kMuted, 0, QFont::Medium);
    QFont subtitleFont = subtitle->font();
    subtitleFont.setPointSizeF(subtitleFont.pointSizeF() - 2.0);
    subtitleFont.setLetterSpacing(QFont::AbsoluteSpacing, 1.8);
    subtitle->setFont(subtitleFont);
    brandLayout->addWidget(brand);
    brandLayout->addWidget(subtitle);
    layout->addWidget(brandBox);

    layout->addStretch(1);

    auto* version = Label(QStringLiteral("v") + QStringLiteral(RECROSSHAIR_VERSION_A), kMuted);
    version->setAttribute(Qt::WA_TransparentForMouseEvents);
    QFont versionFont = version->font();
    versionFont.setPointSizeF(versionFont.pointSizeF() - 1.5);
    version->setFont(versionFont);
    layout->addWidget(version, 0, Qt::AlignVCenter);

    m_pill = new StatusPill;
    layout->addWidget(m_pill, 0, Qt::AlignVCenter);

    auto* minimize = new IconButton(IconButton::Minimize);
    auto* close = new IconButton(IconButton::Close);
    connect(minimize, &QAbstractButton::clicked, this, &QWidget::showMinimized);
    connect(close, &QAbstractButton::clicked, this, &QWidget::close);
    layout->addWidget(minimize, 0, Qt::AlignVCenter);
    layout->addWidget(close, 0, Qt::AlignVCenter);
    return header;
}

QWidget* MainWindow::BuildCrosshairPage() {
    auto* page = new QWidget;
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(10);

    // --- Sorgente ---
    auto* sourceCard = new Card;
    auto* sourceLayout = sourceCard->body();
    auto* sourceHeader = new QHBoxLayout;
    sourceHeader->setContentsMargins(0, 0, 0, 0);
    sourceHeader->setSpacing(8);
    sourceHeader->addWidget(SectionLabel(QStringLiteral("Sorgente")));
    sourceHeader->addStretch(1);
    m_sourceTabs = new SegmentedTabs({QStringLiteral("Codice"), QStringLiteral("Immagine")}, 28);
    m_sourceTabs->setFixedWidth(200);
    connect(m_sourceTabs, &SegmentedTabs::currentChanged, this, [this](int index) {
        m_config.source = index == 0 ? mirino::kSourceCode : mirino::kSourceImage;
        if (m_config.source == mirino::kSourceImage) {
            EnsureImageLoaded();
        }
        m_codeRow->setVisible(index == 0);
        m_imageRow->setVisible(index == 1);
        ConfigChanged();
    });
    sourceHeader->addWidget(m_sourceTabs);
    sourceLayout->addLayout(sourceHeader);

    m_codeRow = new QWidget;
    auto* codeLayout = new QHBoxLayout(m_codeRow);
    codeLayout->setContentsMargins(0, 0, 0, 0);
    codeLayout->setSpacing(8);
    m_codeEdit = new QLineEdit(m_codeText);
    m_codeEdit->setPlaceholderText(QStringLiteral("Incolla qui il codice..."));
    m_codeEdit->setMinimumHeight(34);
    auto* importButton = new GlowButton(QStringLiteral("Importa"), GlowButton::Primary);
    importButton->setFixedWidth(112);
    connect(importButton, &QAbstractButton::clicked, this, &MainWindow::ImportCode);
    codeLayout->addWidget(m_codeEdit, 1);
    codeLayout->addWidget(importButton);
    sourceLayout->addWidget(m_codeRow);

    m_imageRow = new QWidget;
    auto* imageLayout = new QHBoxLayout(m_imageRow);
    imageLayout->setContentsMargins(0, 0, 0, 0);
    imageLayout->setSpacing(8);
    m_imageEdit = new QLineEdit;
    m_imageEdit->setReadOnly(true);
    m_imageEdit->setMinimumHeight(34);
    auto* browseButton = new GlowButton(QStringLiteral("Sfoglia..."));
    browseButton->setFixedWidth(112);
    connect(browseButton, &QAbstractButton::clicked, this, &MainWindow::BrowseImage);
    imageLayout->addWidget(m_imageEdit, 1);
    imageLayout->addWidget(browseButton);
    sourceLayout->addWidget(m_imageRow);

    m_importLabel = Label(QStringLiteral("Pronto. Incolla un codice e premi Importa."), kMuted);
    QFont importFont = m_importLabel->font();
    importFont.setPointSizeF(importFont.pointSizeF() - 0.5);
    m_importLabel->setFont(importFont);
    m_importLabel->setFixedHeight(18);
    sourceLayout->addWidget(m_importLabel);
    layout->addWidget(sourceCard);

    // --- Aspetto ---
    auto* lookCard = new Card;
    auto* lookLayout = lookCard->body();
    auto* lookHeader = new QHBoxLayout;
    lookHeader->setContentsMargins(0, 0, 0, 0);
    lookHeader->setSpacing(8);
    lookHeader->addWidget(SectionLabel(QStringLiteral("Aspetto")));
    lookHeader->addStretch(1);
    auto* resetButton = new GlowButton(QStringLiteral("Ripristina"));
    resetButton->setFixedSize(104, 26);
    connect(resetButton, &QAbstractButton::clicked, this, &MainWindow::ResetAppearance);
    lookHeader->addWidget(resetButton);
    lookLayout->addLayout(lookHeader);

    auto* sliderBox = new QWidget;
    auto* sliderLayout = new QVBoxLayout(sliderBox);
    sliderLayout->setContentsMargins(0, 0, 0, 0);
    sliderLayout->setSpacing(2);

    for (int i = 0; i < 9; ++i) {
        auto* row = new QWidget;
        row->setFixedHeight(23);
        auto* rowLayout = new QHBoxLayout(row);
        rowLayout->setContentsMargins(0, 0, 0, 0);
        rowLayout->setSpacing(8);

        auto* name = Label(QString::fromUtf8(kSliders[i].label), kMuted);
        name->setFixedWidth(86);
        rowLayout->addWidget(name);

        m_sliders[i] = new SmoothSlider;
        m_sliders[i]->setRange(kSliders[i].minRaw, kSliders[i].maxRaw);
        connect(m_sliders[i], &SmoothSlider::valueChanged, this, [this, i](int raw) {
            ApplySliderToConfig(i, raw);
            m_sliderValues[i]->setText(FormatSlider(i, raw));
            ConfigChanged();
        });
        rowLayout->addWidget(m_sliders[i], 1);

        m_sliderValues[i] = Label(QStringLiteral("0"), kText);
        m_sliderValues[i]->setFixedWidth(62);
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
    m_colorButton = new GlowButton(QStringLiteral("Colore principale"));
    m_outlineColorButton = new GlowButton(QStringLiteral("Colore contorno"));
    connect(m_colorButton, &QAbstractButton::clicked, this, [this] { PickColor(false); });
    connect(m_outlineColorButton, &QAbstractButton::clicked, this, [this] { PickColor(true); });
    colorsLayout->addWidget(m_colorButton, 1);
    colorsLayout->addWidget(m_outlineColorButton, 1);
    extraLayout->addWidget(colors);

    auto* switches = new QWidget;
    auto* switchesLayout = new QHBoxLayout(switches);
    switchesLayout->setContentsMargins(0, 0, 0, 0);
    switchesLayout->setSpacing(18);
    m_tStyleSwitch = new ToggleSwitch(QStringLiteral("Stile T"));
    m_outerSwitch = new ToggleSwitch(QStringLiteral("Linee esterne"));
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

    m_scaleSwitch = new ToggleSwitch(QStringLiteral("Scala con la risoluzione"));
    connect(m_scaleSwitch, &QAbstractButton::clicked, this, [this](bool on) {
        m_config.resolutionMode = on ? mirino::kScaleWithHeight : mirino::kAbsolutePixels;
        ConfigChanged();
    });
    extraLayout->addWidget(m_scaleSwitch);

    auto* shapeRow = new QWidget;
    auto* shapeLayout = new QHBoxLayout(shapeRow);
    shapeLayout->setContentsMargins(0, 0, 0, 0);
    shapeLayout->setSpacing(8);
    auto* shapeLabel = Label(QStringLiteral("Forma"), kMuted);
    shapeLabel->setFixedWidth(86);
    m_shapeCombo = new QComboBox;
    m_shapeCombo->addItems({QStringLiteral("Croce"), QStringLiteral("Cerchio"),
                            QStringLiteral("Quadrato"), QStringLiteral("Solo punto")});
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
    return page;
}

QWidget* MainWindow::BuildOverlayPage() {
    auto* page = new QWidget;
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(10);

    auto* modeCard = new Card;
    auto* modeLayout = modeCard->body();
    auto* modeHeader = new QHBoxLayout;
    modeHeader->setContentsMargins(0, 0, 0, 0);
    modeHeader->setSpacing(8);
    modeHeader->addWidget(SectionLabel(QStringLiteral("Modalità")));
    modeHeader->addStretch(1);
    m_modeTabs = new SegmentedTabs({QStringLiteral("Esterna"), QStringLiteral("Iniettata")}, 28);
    m_modeTabs->setFixedWidth(220);
    connect(m_modeTabs, &SegmentedTabs::currentChanged, this, [this](int index) {
        m_config.overlayMode = index == 0 ? mirino::kOverlayExternal : mirino::kOverlayInjected;
        UpdateModeVisibility();
        UpdateOverlay();
        ScheduleSave();
        if (m_config.overlayMode == mirino::kOverlayInjected) {
            std::wstring antiCheat;
            if (mirino::FindRunningAntiCheat(&antiCheat)) {
                SetStatus(QStringLiteral("Anti-cheat rilevato (%1): l'iniezione è bloccata.")
                              .arg(QString::fromStdWString(antiCheat)),
                          kError);
            } else {
                SetStatus(QStringLiteral("Modalità iniettata: può essere rilevata dagli anti-cheat."),
                          kMuted);
            }
        } else {
            SetStatus(QStringLiteral("Overlay esterno: non inietta nulla nel gioco."), kMuted);
        }
    });
    modeHeader->addWidget(m_modeTabs);
    modeLayout->addLayout(modeHeader);

    auto* monitorRow = new QWidget;
    auto* monitorLayout = new QHBoxLayout(monitorRow);
    monitorLayout->setContentsMargins(0, 0, 0, 0);
    monitorLayout->setSpacing(8);
    auto* monitorLabel = Label(QStringLiteral("Monitor"), kMuted);
    monitorLabel->setFixedWidth(86);
    m_monitorCombo = new QComboBox;
    m_monitorCombo->setMinimumHeight(34);
    connect(m_monitorCombo, &QComboBox::currentIndexChanged, this, [this](int index) {
        if (index < 0) {
            return;
        }
        m_config.monitorIndex = index;
        RefreshPreview();
        UpdateOverlay();
        ScheduleSave();
    });
    auto* refreshMonitors = new GlowButton(QStringLiteral("Aggiorna"));
    refreshMonitors->setFixedWidth(96);
    connect(refreshMonitors, &QAbstractButton::clicked, this, [this] {
        RefreshMonitors();
        SetStatus(QStringLiteral("Monitor aggiornati."), kMuted);
    });
    monitorLayout->addWidget(monitorLabel);
    monitorLayout->addWidget(m_monitorCombo, 1);
    monitorLayout->addWidget(refreshMonitors);
    modeLayout->addWidget(monitorRow);

    m_processRow = new QWidget;
    auto* processRow = m_processRow;
    auto* processLayout = new QHBoxLayout(processRow);
    processLayout->setContentsMargins(0, 0, 0, 0);
    processLayout->setSpacing(8);
    auto* processLabel = Label(QStringLiteral("Processo"), kMuted);
    processLabel->setFixedWidth(86);
    m_processCombo = new QComboBox;
    m_processCombo->setMinimumHeight(34);
    auto* refreshProcesses = new GlowButton(QStringLiteral("Aggiorna"));
    refreshProcesses->setFixedWidth(96);
    connect(refreshProcesses, &QAbstractButton::clicked, this, [this] {
        RefreshProcesses();
        SetStatus(QStringLiteral("Elenco processi aggiornato (%1 finestre).")
                      .arg(m_processes.size()),
                  kMuted);
    });
    processLayout->addWidget(processLabel);
    processLayout->addWidget(m_processCombo, 1);
    processLayout->addWidget(refreshProcesses);
    modeLayout->addWidget(processRow);
    layout->addWidget(modeCard);

    auto* actionCard = new Card;
    auto* actionLayout = actionCard->body();
    actionLayout->addWidget(SectionLabel(QStringLiteral("Azioni")));

    m_actionsRow = new QWidget;
    auto* actions = m_actionsRow;
    auto* actionsLayout = new QHBoxLayout(actions);
    actionsLayout->setContentsMargins(0, 0, 0, 0);
    actionsLayout->setSpacing(8);
    auto* injectButton = new GlowButton(QStringLiteral("Inietta nel processo"));
    auto* launchButton = new GlowButton(QStringLiteral("Avvia gioco e inietta..."));
    connect(injectButton, &QAbstractButton::clicked, this, &MainWindow::InjectSelectedProcess);
    connect(launchButton, &QAbstractButton::clicked, this, &MainWindow::LaunchAndInject);
    actionsLayout->addWidget(injectButton, 1);
    actionsLayout->addWidget(launchButton, 1);
    actionLayout->addWidget(actions);

    m_toggleButton = new GlowButton(QStringLiteral("Attiva overlay"), GlowButton::Primary);
    m_toggleButton->setMinimumHeight(46);
    connect(m_toggleButton, &QAbstractButton::clicked, this, &MainWindow::ToggleOverlay);
    actionLayout->addWidget(m_toggleButton);
    layout->addWidget(actionCard);

    auto* infoCard = new Card;
    auto* infoLayout = infoCard->body();
    infoLayout->addWidget(SectionLabel(QStringLiteral("Come funziona")));
    auto* info = new QLabel(QString::fromWCharArray(kOverlayInfo));
    info->setWordWrap(true);
    info->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    info->setTextFormat(Qt::PlainText);
    info->setStyleSheet(QStringLiteral("color: #8FA0B3; background: transparent;"));
    QFont infoFont = info->font();
    infoFont.setPointSizeF(infoFont.pointSizeF() - 1.0);
    info->setFont(infoFont);
    infoLayout->addWidget(info, 1);
    layout->addWidget(infoCard, 1);
    return page;
}

QWidget* MainWindow::BuildFooter() {
    auto* footer = new QWidget;
    footer->setFixedHeight(66);
    auto* layout = new QVBoxLayout(footer);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(2);

    auto* divider = new QWidget;
    divider->setFixedHeight(1);
    divider->setStyleSheet(QStringLiteral("background: #1A232E;"));
    layout->addWidget(divider);

    auto* statusRow = new QWidget;
    auto* statusLayout = new QHBoxLayout(statusRow);
    statusLayout->setContentsMargins(0, 4, 0, 0);
    statusLayout->setSpacing(8);
    m_statusDot = new StatusDot;
    m_statusLabel = Label(QStringLiteral("Pronto."), kMuted);
    QFont statusFont = m_statusLabel->font();
    statusFont.setPointSizeF(statusFont.pointSizeF() - 0.5);
    m_statusLabel->setFont(statusFont);
    statusLayout->addWidget(m_statusDot, 0, Qt::AlignVCenter);
    statusLayout->addWidget(m_statusLabel, 1);
    layout->addWidget(statusRow);

    auto* hint = Label(
        QStringLiteral("Chiudi la finestra: ReCrosshair resta nella tray."), kMuted);
    QFont hintFont = hint->font();
    hintFont.setPointSizeF(hintFont.pointSizeF() - 1.5);
    hint->setFont(hintFont);
    layout->addWidget(hint);

    auto* credit = new TextLink(QStringLiteral("AntiQu4t0  ·  github.com/AntiQu4t0"));
    connect(credit, &QAbstractButton::clicked, this, [] {
        ShellExecuteW(nullptr, L"open", L"https://github.com/AntiQu4t0", nullptr, nullptr,
                      SW_SHOWNORMAL);
    });
    layout->addWidget(credit, 0, Qt::AlignLeft);
    return footer;
}

// ---------------------------------------------------------------------------
// Impostazioni
// ---------------------------------------------------------------------------

void MainWindow::LoadSettings() {
    const QString path = SettingsPath();
    if (path.isEmpty()) {
        return;
    }
    QSettings settings(path, QSettings::IniFormat);
    settings.beginGroup(QStringLiteral("recrosshair"));

    m_config.source = settings.value(QStringLiteral("source"), m_config.source).toInt();
    m_config.shape = settings.value(QStringLiteral("shape"), m_config.shape).toInt();
    m_config.color = settings.value(QStringLiteral("color"), QStringLiteral("FF00FFFF"))
                         .toString()
                         .toUInt(nullptr, 16);
    m_config.outlineColor =
        settings.value(QStringLiteral("outlineColor"), QStringLiteral("FF000000"))
            .toString()
            .toUInt(nullptr, 16);
    m_config.scale = settings.value(QStringLiteral("scale"), m_config.scale).toFloat();
    m_config.referenceHeight =
        settings.value(QStringLiteral("referenceHeight"), m_config.referenceHeight).toFloat();
    m_config.resolutionMode =
        settings.value(QStringLiteral("resolutionMode"), m_config.resolutionMode).toInt();
    m_config.tStyle = settings.value(QStringLiteral("tStyle"), m_config.tStyle).toInt();
    m_config.outline = settings.value(QStringLiteral("outline"), m_config.outline).toInt();
    m_config.outlineSize =
        settings.value(QStringLiteral("outlineSize"), m_config.outlineSize).toFloat();
    m_config.dotEnabled = settings.value(QStringLiteral("dotEnabled"), m_config.dotEnabled).toInt();
    m_config.dotSize = settings.value(QStringLiteral("dotSize"), m_config.dotSize).toFloat();
    m_config.dotOpacity =
        settings.value(QStringLiteral("dotOpacity"), m_config.dotOpacity).toFloat();
    m_config.inner.enabled =
        settings.value(QStringLiteral("innerEnabled"), m_config.inner.enabled).toInt();
    m_config.inner.length =
        settings.value(QStringLiteral("innerLength"), m_config.inner.length).toFloat();
    m_config.inner.lengthVertical =
        settings.value(QStringLiteral("innerLengthV"), m_config.inner.lengthVertical).toFloat();
    m_config.inner.thickness =
        settings.value(QStringLiteral("innerThickness"), m_config.inner.thickness).toFloat();
    m_config.inner.gap = settings.value(QStringLiteral("innerGap"), m_config.inner.gap).toFloat();
    m_config.inner.opacity =
        settings.value(QStringLiteral("innerOpacity"), m_config.inner.opacity).toFloat();
    m_config.outer.enabled =
        settings.value(QStringLiteral("outerEnabled"), m_config.outer.enabled).toInt();
    m_config.outer.length =
        settings.value(QStringLiteral("outerLength"), m_config.outer.length).toFloat();
    m_config.outer.lengthVertical =
        settings.value(QStringLiteral("outerLengthV"), m_config.outer.lengthVertical).toFloat();
    m_config.outer.thickness =
        settings.value(QStringLiteral("outerThickness"), m_config.outer.thickness).toFloat();
    m_config.outer.gap = settings.value(QStringLiteral("outerGap"), m_config.outer.gap).toFloat();
    m_config.outer.opacity =
        settings.value(QStringLiteral("outerOpacity"), m_config.outer.opacity).toFloat();
    m_config.offsetX = settings.value(QStringLiteral("offsetX"), m_config.offsetX).toFloat();
    m_config.offsetY = settings.value(QStringLiteral("offsetY"), m_config.offsetY).toFloat();
    m_config.monitorIndex =
        settings.value(QStringLiteral("monitor"), m_config.monitorIndex).toInt();
    m_config.overlayMode =
        settings.value(QStringLiteral("overlayMode"), m_config.overlayMode).toInt();
    mirino::SetImagePath(&m_config,
                         settings.value(QStringLiteral("image")).toString().toStdWString());
    m_codeText = settings.value(QStringLiteral("code")).toString();
    settings.endGroup();

    m_config.source = std::clamp(m_config.source, 0, 1);
    m_config.shape = std::clamp(m_config.shape, 0, 3);
    m_config.resolutionMode = std::clamp(m_config.resolutionMode, 0, 1);
    m_config.overlayMode = std::clamp(m_config.overlayMode, 0, 1);
    m_config.monitorIndex = std::max(m_config.monitorIndex, 0);
    m_config.scale = std::clamp(m_config.scale, 0.25f, 3.0f);
    m_config.referenceHeight = std::clamp(m_config.referenceHeight, 240.0f, 4320.0f);
    m_config.magic = mirino::kConfigMagic;
    m_config.version = mirino::kConfigVersion;
}

void MainWindow::SaveSettings() const {
    const QString path = SettingsPath();
    if (path.isEmpty()) {
        return;
    }
    QSettings settings(path, QSettings::IniFormat);
    settings.beginGroup(QStringLiteral("recrosshair"));
    settings.setValue(QStringLiteral("source"), m_config.source);
    settings.setValue(QStringLiteral("shape"), m_config.shape);
    settings.setValue(QStringLiteral("color"),
                      QStringLiteral("%1").arg(m_config.color, 8, 16, QLatin1Char('0')).toUpper());
    settings.setValue(QStringLiteral("outlineColor"),
                      QStringLiteral("%1")
                          .arg(m_config.outlineColor, 8, 16, QLatin1Char('0'))
                          .toUpper());
    settings.setValue(QStringLiteral("scale"), double(m_config.scale));
    settings.setValue(QStringLiteral("referenceHeight"), double(m_config.referenceHeight));
    settings.setValue(QStringLiteral("resolutionMode"), m_config.resolutionMode);
    settings.setValue(QStringLiteral("tStyle"), m_config.tStyle);
    settings.setValue(QStringLiteral("outline"), m_config.outline);
    settings.setValue(QStringLiteral("outlineSize"), double(m_config.outlineSize));
    settings.setValue(QStringLiteral("dotEnabled"), m_config.dotEnabled);
    settings.setValue(QStringLiteral("dotSize"), double(m_config.dotSize));
    settings.setValue(QStringLiteral("dotOpacity"), double(m_config.dotOpacity));
    settings.setValue(QStringLiteral("innerEnabled"), m_config.inner.enabled);
    settings.setValue(QStringLiteral("innerLength"), double(m_config.inner.length));
    settings.setValue(QStringLiteral("innerLengthV"), double(m_config.inner.lengthVertical));
    settings.setValue(QStringLiteral("innerThickness"), double(m_config.inner.thickness));
    settings.setValue(QStringLiteral("innerGap"), double(m_config.inner.gap));
    settings.setValue(QStringLiteral("innerOpacity"), double(m_config.inner.opacity));
    settings.setValue(QStringLiteral("outerEnabled"), m_config.outer.enabled);
    settings.setValue(QStringLiteral("outerLength"), double(m_config.outer.length));
    settings.setValue(QStringLiteral("outerLengthV"), double(m_config.outer.lengthVertical));
    settings.setValue(QStringLiteral("outerThickness"), double(m_config.outer.thickness));
    settings.setValue(QStringLiteral("outerGap"), double(m_config.outer.gap));
    settings.setValue(QStringLiteral("outerOpacity"), double(m_config.outer.opacity));
    settings.setValue(QStringLiteral("offsetX"), double(m_config.offsetX));
    settings.setValue(QStringLiteral("offsetY"), double(m_config.offsetY));
    settings.setValue(QStringLiteral("monitor"), m_config.monitorIndex);
    settings.setValue(QStringLiteral("overlayMode"), m_config.overlayMode);
    settings.setValue(QStringLiteral("image"),
                      QString::fromStdWString(mirino::GetImagePath(m_config)));
    settings.setValue(QStringLiteral("code"), m_codeText);
    settings.endGroup();
}

void MainWindow::ScheduleSave() {
    if (m_saveTimer) {
        m_saveTimer->start();
    }
}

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

void MainWindow::ApplyConfigToControls() {
    if (m_codeEdit) {
        m_codeEdit->setText(m_codeText);
    }
    if (m_imageEdit) {
        m_imageEdit->setText(QString::fromStdWString(mirino::GetImagePath(m_config)));
    }
    for (int i = 0; i < 9; ++i) {
        if (!m_sliders[i]) {
            continue;
        }
        const int raw = SliderRawFromConfig(i);
        m_sliders[i]->setValue(raw);
        m_sliderValues[i]->setText(FormatSlider(i, raw));
    }
    if (m_shapeCombo) {
        m_shapeCombo->setCurrentIndex(std::clamp(m_config.shape, 0, 3));
    }
    if (m_sourceTabs) {
        m_sourceTabs->setCurrentIndex(m_config.source == mirino::kSourceCode ? 0 : 1, false);
        m_codeRow->setVisible(m_config.source == mirino::kSourceCode);
        m_imageRow->setVisible(m_config.source == mirino::kSourceImage);
    }
    if (m_modeTabs) {
        m_modeTabs->setCurrentIndex(m_config.overlayMode == mirino::kOverlayExternal ? 0 : 1,
                                    false);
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

void MainWindow::EnsureImageLoaded() {
    const std::wstring path = mirino::GetImagePath(m_config);
    FILETIME writeTime{};
    bool exists = false;
    WIN32_FILE_ATTRIBUTE_DATA attributes{};
    if (!path.empty() &&
        GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &attributes)) {
        writeTime = attributes.ftLastWriteTime;
        exists = true;
    }
    const QString pathText = QString::fromStdWString(path);
    const bool changed = pathText != m_imagePathLoaded ||
                         CompareFileTime(&writeTime, &m_imageTime) != 0;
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
    m_preview->setImage(ToQImage(bitmap));
    m_preview->setReference(reference);

    QString description;
    if (m_config.source == mirino::kSourceImage) {
        description = bitmap.Empty()
                          ? QStringLiteral("Immagine: file non valido")
                          : QStringLiteral("Immagine: ") +
                                QString::fromStdWString(
                                    FileNameOf(mirino::GetImagePath(m_config)));
    } else if (m_config.resolutionMode == mirino::kAbsolutePixels) {
        description = QStringLiteral("Pixel assoluti (come Valorant)");
    } else {
        description = QStringLiteral("Scala con la risoluzione (come CS2)");
    }
    m_preview->setDescription(description);
    m_preview->setEmptyText(m_config.source == mirino::kSourceImage
                                ? QStringLiteral("Immagine non caricata")
                                : QStringLiteral("Nessuna linea attiva"));
}

void MainWindow::PublishShared() {
    if (!m_shared) {
        return;
    }
    const bool injected = m_active && m_config.overlayMode == mirino::kOverlayInjected;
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
        bitmap = mirino::RenderImageOverlay(m_imageCache, m_config,
                                            monitor.rect.bottom - monitor.rect.top);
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
    m_active = !m_active;
    if (m_toggleButton) {
        m_toggleButton->setText(m_active ? QStringLiteral("Disattiva overlay")
                                         : QStringLiteral("Attiva overlay"));
        m_toggleButton->setKind(m_active ? GlowButton::Secondary : GlowButton::Primary);
    }
    if (m_pill) {
        m_pill->setActive(m_active);
    }
    if (m_trayToggle) {
        m_trayToggle->setText(m_active ? QStringLiteral("Disattiva crosshair")
                                       : QStringLiteral("Attiva crosshair"));
        m_trayToggle->setChecked(m_active);
    }
    UpdateOverlay();
    if (m_active) {
        if (m_config.overlayMode == mirino::kOverlayInjected) {
            std::wstring antiCheat;
            if (mirino::FindRunningAntiCheat(&antiCheat)) {
                SetStatus(QStringLiteral("Anti-cheat rilevato (%1): l'iniezione è bloccata.")
                              .arg(QString::fromStdWString(antiCheat)),
                          kError);
            } else {
                SetStatus(QStringLiteral("Overlay attivo: seleziona un processo e premi Inietta."),
                          kAccent);
            }
        } else {
            SetStatus(QStringLiteral("Overlay attivo (finestra esterna)."), kAccent);
        }
    } else {
        SetStatus(QStringLiteral("Overlay spento."), kMuted);
    }
}

// ---------------------------------------------------------------------------
// Comandi
// ---------------------------------------------------------------------------

void MainWindow::ImportCode() {
    const QString text = m_codeEdit->text().trimmed();
    if (text.isEmpty()) {
        SetImportStatus(QStringLiteral("Incolla prima un codice crosshair."), kError);
        return;
    }
    const std::string utf8 = text.toStdString();
    const mirino::ImportResult result = mirino::ImportCrosshairCode(utf8, m_config);
    if (!result.ok) {
        SetImportStatus(QStringLiteral("Import non riuscito: %1")
                            .arg(QString::fromStdWString(result.detail)),
                        kError);
        return;
    }
    m_config = result.config;
    m_codeText = text;
    ApplyConfigToControls();
    RefreshPreview();
    UpdateOverlay();
    SetImportStatus(QStringLiteral("%1 importato. %2")
                        .arg(QString::fromStdWString(result.source),
                             QString::fromStdWString(result.detail)),
                    kAccent);
    SetStatus(QStringLiteral("Codice importato da %1.")
                  .arg(QString::fromStdWString(result.source)),
              kAccent);
    SaveSettings();
}

void MainWindow::BrowseImage() {
    const QString file = QFileDialog::getOpenFileName(
        this, QStringLiteral("Scegli l'immagine del mirino"), QString(),
        QStringLiteral("Immagini (*.png *.jpg *.jpeg *.bmp *.gif *.tif *.tiff)"));
    if (file.isEmpty()) {
        return;
    }
    mirino::SetImagePath(&m_config, file.toStdWString());
    m_config.source = mirino::kSourceImage;
    m_imageEdit->setText(file);
    m_imagePathLoaded.clear();
    EnsureImageLoaded();
    ApplyConfigToControls();
    RefreshPreview();
    UpdateOverlay();
    SaveSettings();
    if (m_imageCache.Empty()) {
        SetImportStatus(QStringLiteral("Immagine non leggibile: scegli un PNG, JPG o BMP."),
                        kError);
    } else {
        SetImportStatus(QStringLiteral("Immagine caricata: %1").arg(QFileInfo(file).fileName()),
                        kAccent);
    }
}

void MainWindow::PickColor(bool outline) {
    const uint32_t current = outline ? m_config.outlineColor : m_config.color;
    const QColor initial(mirino::ColorR(current), mirino::ColorG(current),
                         mirino::ColorB(current));
    const QColor chosen = QColorDialog::getColor(
        initial, this, outline ? QStringLiteral("Colore contorno")
                               : QStringLiteral("Colore principale"));
    if (!chosen.isValid()) {
        return;
    }
    const uint32_t color =
        mirino::MakeColor(uint8_t(chosen.red()), uint8_t(chosen.green()),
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
    SetStatus(QStringLiteral("Crosshair ripristinato ai valori predefiniti."), kMuted);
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
        m_monitorCombo->addItem(
            QStringLiteral("%1: %2x%3%4")
                .arg(i + 1)
                .arg(monitor.rect.right - monitor.rect.left)
                .arg(monitor.rect.bottom - monitor.rect.top)
                .arg(monitor.primary ? QStringLiteral(" (primario)") : QString()));
    }
    if (m_monitors.empty()) {
        m_config.monitorIndex = 0;
    } else {
        m_config.monitorIndex = std::clamp(m_config.monitorIndex, 0, int(m_monitors.size()) - 1);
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
        m_processCombo->addItem(
            QStringLiteral("%1 — %2 (PID %3)")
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
        SetStatus(QStringLiteral("Seleziona prima un processo dall'elenco."), kError);
        return;
    }
    const DWORD pid = DWORD(m_processCombo->currentData().toULongLong());

    std::wstring antiCheat;
    if (mirino::FindRunningAntiCheat(&antiCheat)) {
        SetStatus(QStringLiteral("Anti-cheat rilevato (%1): iniezione bloccata. Usa l'overlay "
                                 "esterno.")
                      .arg(QString::fromStdWString(antiCheat)),
                  kError);
        return;
    }

    HANDLE query = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!query) {
        SetStatus(QStringLiteral("Non riesco a verificare il processo (errore %1). Iniezione "
                                 "bloccata per sicurezza.")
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
        SetStatus(QStringLiteral("Impossibile identificare il processo: iniezione bloccata."),
                  kError);
        return;
    }
    const std::wstring targetName = FileNameOf(imagePath);
    if (mirino::IsProtectedGameName(targetName)) {
        SetStatus(QStringLiteral("\"%1\" usa un anti-cheat: iniezione bloccata. Usa l'overlay "
                                 "esterno.")
                      .arg(QString::fromStdWString(targetName)),
                  kError);
        return;
    }
    if (wow64) {
        SetStatus(QStringLiteral("Il processo è a 32 bit: ReCrosshair supporta solo giochi a 64 "
                                 "bit."),
                  kError);
        return;
    }

    const QString question =
        QStringLiteral("Stai per iniettare ReCrosshairHook.dll in \"%1\".\n\n"
                       "L'iniezione può essere rilevata dagli anti-cheat e causare la "
                       "sospensione o il ban dell'account. Usala solo su giochi senza "
                       "anti-cheat.\n\nContinuare?")
            .arg(QString::fromStdWString(targetName));
    if (QMessageBox::question(this, QStringLiteral("ReCrosshair — conferma iniezione"), question,
                              QMessageBox::Yes | QMessageBox::No, QMessageBox::No) !=
        QMessageBox::Yes) {
        SetStatus(QStringLiteral("Iniezione annullata."), kMuted);
        return;
    }

    HANDLE process = OpenProcess(PROCESS_CREATE_THREAD | PROCESS_QUERY_INFORMATION |
                                     PROCESS_VM_OPERATION | PROCESS_VM_WRITE | PROCESS_VM_READ,
                                 FALSE, pid);
    if (!process) {
        SetStatus(QStringLiteral("Accesso al processo negato (errore %1). Avvia ReCrosshair "
                                 "come amministratore o usa l'overlay esterno.")
                      .arg(GetLastError()),
                  kError);
        return;
    }
    std::wstring error;
    const bool injected = mirino::InjectDllIntoProcess(process, HookDllPath(), &error);
    CloseHandle(process);
    if (!injected) {
        SetStatus(QStringLiteral("Iniezione bloccata: %1").arg(QString::fromStdWString(error)),
                  kError);
        return;
    }

    m_config.overlayMode = mirino::kOverlayInjected;
    ApplyConfigToControls();
    m_active = true;
    if (m_toggleButton) {
        m_toggleButton->setText(QStringLiteral("Disattiva overlay"));
        m_toggleButton->setKind(GlowButton::Secondary);
    }
    if (m_pill) {
        m_pill->setActive(true);
    }
    UpdateOverlay();
    SetStatus(QStringLiteral("DLL iniettata nel PID %1. Overlay attivo.").arg(pid), kAccent);
    SaveSettings();
}

void MainWindow::LaunchAndInject() {
    const QString file = QFileDialog::getOpenFileName(
        this, QStringLiteral("Scegli il gioco da avviare"), QString(),
        QStringLiteral("Eseguibili (*.exe)"));
    if (file.isEmpty()) {
        return;
    }
    std::wstring antiCheat;
    if (mirino::FindRunningAntiCheat(&antiCheat)) {
        SetStatus(QStringLiteral("Anti-cheat rilevato (%1): iniezione bloccata. Usa l'overlay "
                                 "esterno.")
                      .arg(QString::fromStdWString(antiCheat)),
                  kError);
        return;
    }
    const std::wstring targetName = FileNameOf(file.toStdWString());
    if (mirino::IsProtectedGameName(targetName)) {
        SetStatus(QStringLiteral("\"%1\" usa un anti-cheat: iniezione bloccata. Usa l'overlay "
                                 "esterno.")
                      .arg(QString::fromStdWString(targetName)),
                  kError);
        return;
    }

    const QString question =
        QStringLiteral("Stai per avviare \"%1\" e iniettare ReCrosshairHook.dll.\n\n"
                       "L'iniezione può essere rilevata dagli anti-cheat e causare la "
                       "sospensione o il ban dell'account. Usala solo su giochi senza "
                       "anti-cheat.\n\nContinuare?")
            .arg(QString::fromStdWString(targetName));
    if (QMessageBox::question(this, QStringLiteral("ReCrosshair — conferma avvio e iniezione"),
                              question, QMessageBox::Yes | QMessageBox::No,
                              QMessageBox::No) != QMessageBox::Yes) {
        SetStatus(QStringLiteral("Avvio annullato."), kMuted);
        return;
    }

    DWORD pid = 0;
    std::wstring error;
    if (!mirino::LaunchAndInject(file.toStdWString(), HookDllPath(), &pid, &error)) {
        SetStatus(QStringLiteral("Avvio/iniezione: %1").arg(QString::fromStdWString(error)),
                  kError);
        return;
    }
    m_config.overlayMode = mirino::kOverlayInjected;
    ApplyConfigToControls();
    m_active = true;
    if (m_toggleButton) {
        m_toggleButton->setText(QStringLiteral("Disattiva overlay"));
        m_toggleButton->setKind(GlowButton::Secondary);
    }
    if (m_pill) {
        m_pill->setActive(true);
    }
    UpdateOverlay();
    RefreshProcesses();
    SetStatus(QStringLiteral("Gioco avviato (PID %1) con overlay iniettato.").arg(pid), kAccent);
    SaveSettings();
}

// ---------------------------------------------------------------------------
// Aggiornamenti automatici
// ---------------------------------------------------------------------------

void MainWindow::selectTab(int index) {
    if (m_tabs) {
        m_tabs->setCurrentIndex(index);
    }
}

void MainWindow::selectMode(int index) {
    if (m_modeTabs) {
        m_modeTabs->setCurrentIndex(index);
    }
}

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

    QString message = QStringLiteral("È disponibile ReCrosshair v%1 (installata v%2).\n\n")
                          .arg(QString::fromStdWString(m_updateInfo.version),
                               QStringLiteral(RECROSSHAIR_VERSION_A));
    const QString notes = QString::fromStdWString(m_updateInfo.notes).simplified();
    if (!notes.isEmpty()) {
        message += notes.left(400) + QStringLiteral("\n\n");
    }
    message += QStringLiteral("Vuoi installarla ora? ReCrosshair si chiude, si aggiorna e si "
                              "riavvia. Le impostazioni restano.");

    if (QMessageBox::question(this, QStringLiteral("ReCrosshair — aggiornamento disponibile"),
                              message, QMessageBox::Yes | QMessageBox::No,
                              QMessageBox::Yes) != QMessageBox::Yes) {
        SetStatus(QStringLiteral("Aggiornamento v%1 disponibile (rimandato).")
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
    SetStatus(QStringLiteral("Download di ReCrosshair v%1...")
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
        SetStatus(QStringLiteral("Download dell'aggiornamento non riuscito."), kError);
        QMessageBox::warning(this, QStringLiteral("ReCrosshair — aggiornamento"),
                             QStringLiteral("Download non riuscito.\n\n%1\n\nReCrosshair "
                                            "continua con la versione installata.")
                                 .arg(error));
        return;
    }
    m_updatePath = path.toStdWString();
    SetStatus(QStringLiteral("Installazione di ReCrosshair v%1...")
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
        SetStatus(QStringLiteral("Installazione dell'aggiornamento non riuscita."), kError);
        QMessageBox::warning(this, QStringLiteral("ReCrosshair — aggiornamento"),
                             QStringLiteral("Aggiornamento non riuscito.\n\n%1")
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
    m_tray->setToolTip(QStringLiteral("ReCrosshair — crosshair spento"));

    auto* menu = new QMenu;
    menu->setStyleSheet(QStringLiteral(
        "QMenu { background: #0E141C; color: #EAF1F9; border: 1px solid #26323F; padding: 6px; }"
        "QMenu::item { padding: 6px 18px; border-radius: 6px; }"
        "QMenu::item:selected { background: #5CF2C8; color: #061812; }"
        "QMenu::separator { height: 1px; background: #26323F; margin: 4px 8px; }"));

    QAction* show = menu->addAction(QStringLiteral("Apri ReCrosshair"));
    connect(show, &QAction::triggered, this, [this] {
        showNormal();
        raise();
        activateWindow();
    });
    menu->addSeparator();
    m_trayToggle = menu->addAction(QStringLiteral("Attiva crosshair"));
    m_trayToggle->setCheckable(true);
    connect(m_trayToggle, &QAction::triggered, this, &MainWindow::ToggleOverlay);
    menu->addSeparator();
    QAction* quit = menu->addAction(QStringLiteral("Esci"));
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
        m_tray->showMessage(QStringLiteral("ReCrosshair resta in background"),
                            QStringLiteral("Usa l'icona nella tray per attivare o disattivare "
                                           "il crosshair."),
                            QSystemTrayIcon::Information, 4000);
        m_closeHintShown = true;
    }
}

}  // namespace

#include "qt_ui.moc"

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
    palette.setColor(QPalette::Window, kPanel);
    palette.setColor(QPalette::WindowText, kText);
    palette.setColor(QPalette::Base, kInput);
    palette.setColor(QPalette::AlternateBase, kPanelRaised);
    palette.setColor(QPalette::Text, kText);
    palette.setColor(QPalette::Button, kPanelRaised);
    palette.setColor(QPalette::ButtonText, kText);
    palette.setColor(QPalette::Highlight, kAccent);
    palette.setColor(QPalette::HighlightedText, kAccentInk);
    palette.setColor(QPalette::ToolTipBase, kPanelRaised);
    palette.setColor(QPalette::ToolTipText, kText);
    app.setPalette(palette);

    HANDLE mutex = CreateMutexW(nullptr, TRUE, L"Local\\ReCrosshair_App_v1");
    if (mutex && GetLastError() == ERROR_ALREADY_EXISTS) {
        MessageBoxW(nullptr, L"ReCrosshair è già in esecuzione nella tray.", L"ReCrosshair",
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
