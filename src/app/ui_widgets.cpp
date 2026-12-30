#include "app/ui_widgets.h"

#include <QEnterEvent>
#include <QFontMetrics>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPropertyAnimation>
#include <QSignalBlocker>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <QWindow>

#include <algorithm>
#include <cmath>

namespace ui {

// ---------------------------------------------------------------------------
// Frame
// ---------------------------------------------------------------------------

void Frame::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const QRectF box = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    QPainterPath path;
    path.addRoundedRect(box, 16, 16);
    painter.fillPath(path, kCanvas);
    painter.setPen(QPen(kLine, 1.0));
    painter.drawPath(path);
}

// ---------------------------------------------------------------------------
// Card
// ---------------------------------------------------------------------------

Card::Card(QWidget* parent) : QWidget(parent) {
    m_layout = new QVBoxLayout(this);
    m_layout->setContentsMargins(16, 13, 16, 14);
    m_layout->setSpacing(8);
}

void Card::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const QRectF box = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    painter.setPen(QPen(kLine, 1.0));
    painter.setBrush(kSurface);
    painter.drawRoundedRect(box, 12, 12);
}

// ---------------------------------------------------------------------------
// GlowButton
// ---------------------------------------------------------------------------

GlowButton::GlowButton(const QString& text, Kind kind, const QString& icon, QWidget* parent)
    : QAbstractButton(parent), m_kind(kind), m_icon(icon) {
    setText(text);
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::StrongFocus);
    setMinimumHeight(34);
    setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
}

void GlowButton::setKind(Kind kind) {
    m_kind = kind;
    update();
}

void GlowButton::setSwatch(const QColor& color) {
    m_swatch = color;
    m_hasSwatch = color.isValid();
    update();
}

void GlowButton::setIconName(const QString& icon) {
    m_icon = icon;
    update();
}

QSize GlowButton::sizeHint() const {
    const QFontMetrics metrics(font());
    int width = metrics.horizontalAdvance(text()) + 34;
    if (!m_icon.isEmpty()) {
        width += 22;
    }
    if (m_hasSwatch) {
        width += 22;
    }
    return QSize(width, 34);
}

void GlowButton::enterEvent(QEnterEvent*) {
    StartAnimation(m_hoverAnim, this, m_hover, 1.0, 140, [this](qreal v) {
        m_hover = v;
        update();
    });
}

void GlowButton::leaveEvent(QEvent*) {
    StartAnimation(m_hoverAnim, this, m_hover, 0.0, 170, [this](qreal v) {
        m_hover = v;
        update();
    });
}

void GlowButton::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);

    const bool enabled = isEnabled();
    const qreal hot = enabled ? m_hover : 0.0;
    QColor fill;
    QColor border;
    QColor foreground;

    if (!enabled) {
        fill = kRaised;
        border = kLine;
        foreground = kFaint;
    } else if (m_kind == Primary) {
        fill = Mix(kInk, kInkSoft, hot);
        if (isDown()) {
            fill = Mix(fill, kOnAccent, 0.24);
        }
        border = Qt::transparent;
        foreground = kOnAccent;
    } else {
        fill = Mix(kSurface, kRaised, hot);
        border = Mix(kLine, kLineStrong, hot);
        if (isDown()) {
            fill = Mix(fill, kLine, 0.5);
        }
        foreground = kInk;
    }

    const QRectF box = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    painter.setPen(border.alpha() ? QPen(border, 1.0) : QPen(Qt::NoPen));
    painter.setBrush(fill);
    painter.drawRoundedRect(box, 8, 8);

    if (hasFocus()) {
        painter.setBrush(Qt::NoBrush);
        QColor ring = m_kind == Primary && enabled ? QColor(15, 15, 17, 170) : QColor(250, 250, 251, 130);
        painter.setPen(QPen(ring, 1.0, Qt::DashLine));
        painter.drawRoundedRect(box.adjusted(3, 3, -3, -3), 6, 6);
    }

    const QFontMetrics metrics(font());
    const qreal centerY = height() / 2.0;
    int contentWidth = metrics.horizontalAdvance(text());
    if (!m_icon.isEmpty()) {
        contentWidth += 22;
    }
    if (m_hasSwatch) {
        contentWidth += 22;
    }
    qreal x = (width() - contentWidth) / 2.0;

    if (m_hasSwatch) {
        const QRectF swatch(x, centerY - 8.0, 16, 16);
        painter.setPen(QPen(QColor(255, 255, 255, 70), 1.0));
        painter.setBrush(m_swatch);
        painter.drawRoundedRect(swatch, 4, 4);
        x += 22.0;
    }
    if (!m_icon.isEmpty()) {
        DrawIcon(painter, m_icon, QRectF(x, centerY - 8.0, 16, 16), foreground);
        x += 22.0;
    }

    QFont f = font();
    f.setWeight(QFont::DemiBold);
    painter.setFont(f);
    painter.setPen(foreground);
    painter.drawText(QRectF(x, 0, width() - x + 1, height()), Qt::AlignLeft | Qt::AlignVCenter,
                     text());
}

// ---------------------------------------------------------------------------
// IconBtn
// ---------------------------------------------------------------------------

IconBtn::IconBtn(const QString& icon, const QString& tooltip, bool strongHover, QWidget* parent)
    : QAbstractButton(parent), m_icon(icon), m_strong(strongHover) {
    setFixedSize(30, 30);
    setCursor(Qt::PointingHandCursor);
    setToolTip(tooltip);
    setAccessibleName(tooltip);
    setFocusPolicy(Qt::TabFocus);
}

void IconBtn::setIconName(const QString& icon) {
    m_icon = icon;
    update();
}

QSize IconBtn::sizeHint() const {
    return QSize(30, 30);
}

void IconBtn::enterEvent(QEnterEvent*) {
    StartAnimation(m_hoverAnim, this, m_hover, 1.0, 130, [this](qreal v) {
        m_hover = v;
        update();
    });
}

void IconBtn::leaveEvent(QEvent*) {
    StartAnimation(m_hoverAnim, this, m_hover, 0.0, 160, [this](qreal v) {
        m_hover = v;
        update();
    });
}

void IconBtn::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const QRectF box = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    const bool enabled = isEnabled();
    const qreal hot = enabled ? m_hover : 0.0;

    if (hot > 0.01) {
        if (m_strong) {
            painter.setPen(Qt::NoPen);
            painter.setBrush(Mix(kRaised, kInk, hot));
            painter.drawRoundedRect(box, 8, 8);
        } else {
            QColor fill = kRaised;
            fill.setAlphaF(hot);
            painter.setPen(Qt::NoPen);
            painter.setBrush(fill);
            painter.drawRoundedRect(box, 8, 8);
        }
    }

    const QColor iconColor =
        !enabled ? kFaint : (m_strong ? Mix(kMuted, kOnAccent, hot) : Mix(kMuted, kInk, hot));
    DrawIcon(painter, m_icon, QRectF((width() - 16) / 2.0, (height() - 16) / 2.0, 16, 16),
             iconColor);

    if (hasFocus()) {
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(QColor(250, 250, 251, 120), 1.0, Qt::DashLine));
        painter.drawRoundedRect(box.adjusted(3, 3, -3, -3), 6, 6);
    }
}

// ---------------------------------------------------------------------------
// WindowButton
// ---------------------------------------------------------------------------

WindowButton::WindowButton(Kind kind, QWidget* parent) : QAbstractButton(parent), m_kind(kind) {
    setFixedSize(30, 30);
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::NoFocus);
    setToolTip(kind == Minimize ? QStringLiteral("Minimize") : QStringLiteral("Close"));
    setAccessibleName(toolTip());
}

void WindowButton::enterEvent(QEnterEvent*) {
    StartAnimation(m_hoverAnim, this, m_hover, 1.0, 130, [this](qreal v) {
        m_hover = v;
        update();
    });
}

void WindowButton::leaveEvent(QEvent*) {
    StartAnimation(m_hoverAnim, this, m_hover, 0.0, 160, [this](qreal v) {
        m_hover = v;
        update();
    });
}

void WindowButton::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const QRectF box = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    if (m_hover > 0.01) {
        painter.setPen(Qt::NoPen);
        painter.setBrush(m_kind == Close ? Mix(kRaised, kInk, m_hover) : Mix(kSurface, kRaised, m_hover));
        painter.drawRoundedRect(box, 7, 7);
    }
    const QColor iconColor =
        m_kind == Close ? Mix(kMuted, kOnAccent, m_hover) : Mix(kMuted, kInk, m_hover);
    DrawIcon(painter, m_kind == Close ? QStringLiteral("x") : QStringLiteral("minus"),
             QRectF((width() - 16) / 2.0, (height() - 16) / 2.0, 16, 16), iconColor);
}

// ---------------------------------------------------------------------------
// NavButton
// ---------------------------------------------------------------------------

NavButton::NavButton(const QString& icon, const QString& text, QWidget* parent)
    : QAbstractButton(parent), m_icon(icon) {
    setText(text);
    setFixedHeight(38);
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::TabFocus);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

void NavButton::setActive(bool active) {
    m_active = active;
    update();
}

void NavButton::setBadge(int count) {
    m_badge = count;
    update();
}

QSize NavButton::sizeHint() const {
    return QSize(180, 38);
}

void NavButton::enterEvent(QEnterEvent*) {
    StartAnimation(m_hoverAnim, this, m_hover, 1.0, 130, [this](qreal v) {
        m_hover = v;
        update();
    });
}

void NavButton::leaveEvent(QEvent*) {
    StartAnimation(m_hoverAnim, this, m_hover, 0.0, 160, [this](qreal v) {
        m_hover = v;
        update();
    });
}

void NavButton::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const QRectF box = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    const qreal hot = m_active ? 1.0 : m_hover;

    if (m_active || hot > 0.01) {
        painter.setPen(Qt::NoPen);
        painter.setBrush(m_active ? kInk : Mix(kSidebar, kRaised, hot));
        painter.drawRoundedRect(box, 9, 9);
    }
    if (hasFocus()) {
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(m_active ? QColor(15, 15, 17, 170) : QColor(250, 250, 251, 120), 1.0,
                            Qt::DashLine));
        painter.drawRoundedRect(box.adjusted(3, 3, -3, -3), 7, 7);
    }

    const QColor iconColor = m_active ? kOnAccent : Mix(kMuted, kInk, m_hover);
    DrawIcon(painter, m_icon, QRectF(11, (height() - 18) / 2.0, 18, 18), iconColor);

    QFont f = font();
    f.setWeight(m_active ? QFont::DemiBold : QFont::Normal);
    painter.setFont(f);
    painter.setPen(m_active ? kOnAccent : Mix(kInkSoft, kInk, m_hover));
    const qreal textRight = width() - (m_badge > 0 ? 34 : 12);
    painter.drawText(QRectF(38, 0, std::max<qreal>(0, textRight - 38), height()),
                     Qt::AlignLeft | Qt::AlignVCenter, text());

    if (m_badge > 0) {
        QFont badgeFont = font();
        badgeFont.setPointSizeF(std::max(7.0, font().pointSizeF() - 1.0));
        painter.setFont(badgeFont);
        painter.setPen(m_active ? QColor(15, 15, 17, 180) : kMuted);
        painter.drawText(QRectF(0, 0, width() - 12, height()), Qt::AlignRight | Qt::AlignVCenter,
                         QString::number(m_badge));
    }
}

// ---------------------------------------------------------------------------
// ChoiceTile
// ---------------------------------------------------------------------------

ChoiceTile::ChoiceTile(const QString& icon, const QString& title, const QString& subtitle,
                       QWidget* parent)
    : QAbstractButton(parent), m_icon(icon), m_title(title), m_subtitle(subtitle) {
    setCheckable(true);
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::TabFocus);
    setFixedHeight(64);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    connect(this, &QAbstractButton::toggled, this, [this](bool on) { Animate(on ? 1.0 : 0.0); });
}

void ChoiceTile::Animate(qreal target) {
    StartAnimation(m_onAnim, this, m_on, target, 180, [this](qreal v) {
        m_on = v;
        update();
    });
}

void ChoiceTile::setOn(bool on) {
    {
        const QSignalBlocker blocker(this);
        setChecked(on);
    }
    Animate(on ? 1.0 : 0.0);
    update();
}

QSize ChoiceTile::sizeHint() const {
    return QSize(190, 64);
}

void ChoiceTile::enterEvent(QEnterEvent*) {
    StartAnimation(m_hoverAnim, this, m_hover, 1.0, 130, [this](qreal v) {
        m_hover = v;
        update();
    });
}

void ChoiceTile::leaveEvent(QEvent*) {
    StartAnimation(m_hoverAnim, this, m_hover, 0.0, 160, [this](qreal v) {
        m_hover = v;
        update();
    });
}

void ChoiceTile::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const QRectF box = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);

    const QColor border = Mix(Mix(kLine, kLineStrong, m_hover), kInk, m_on);
    painter.setPen(QPen(border, 1.0 + 0.4 * m_on));
    painter.setBrush(Mix(kSurface, kRaised, m_on));
    painter.drawRoundedRect(box, 10, 10);

    const QRectF iconBox(box.left() + 12, box.center().y() - 17, 34, 34);
    painter.setPen(Qt::NoPen);
    painter.setBrush(Mix(kRaised, kInk, m_on));
    painter.drawRoundedRect(iconBox, 9, 9);
    DrawIcon(painter, m_icon,
             QRectF(iconBox.center().x() - 9, iconBox.center().y() - 9, 18, 18),
             Mix(kInkSoft, kOnAccent, m_on));

    const qreal textLeft = iconBox.right() + 10;
    const qreal textWidth = std::max<qreal>(0, box.right() - 34 - textLeft);

    QFont titleFont = font();
    titleFont.setWeight(QFont::DemiBold);
    painter.setFont(titleFont);
    painter.setPen(kInk);
    painter.drawText(QRectF(textLeft, box.top() + 12, textWidth, 19),
                     Qt::AlignLeft | Qt::AlignVCenter,
                     QFontMetrics(titleFont).elidedText(m_title, Qt::ElideRight, int(textWidth)));

    QFont metaFont = font();
    metaFont.setPointSizeF(std::max(7.0, font().pointSizeF() - 1.3));
    painter.setFont(metaFont);
    painter.setPen(kMuted);
    painter.drawText(QRectF(textLeft, box.top() + 31, textWidth, 17),
                     Qt::AlignLeft | Qt::AlignVCenter,
                     QFontMetrics(metaFont).elidedText(m_subtitle, Qt::ElideRight, int(textWidth)));

    const QPointF radio(box.right() - 19, box.center().y());
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(Mix(kFaint, kInk, m_on), 1.4));
    painter.drawEllipse(radio, 7.5, 7.5);
    if (m_on > 0.02) {
        const qreal radius = 4.0 * std::min<qreal>(1.0, m_on);
        painter.setPen(Qt::NoPen);
        painter.setBrush(kInk);
        painter.drawEllipse(radio, radius, radius);
    }

    if (hasFocus()) {
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(QColor(250, 250, 251, 120), 1.0, Qt::DashLine));
        painter.drawRoundedRect(box.adjusted(3, 3, -3, -3), 8, 8);
    }
}

// ---------------------------------------------------------------------------
// ToggleSwitch
// ---------------------------------------------------------------------------

ToggleSwitch::ToggleSwitch(const QString& text, QWidget* parent) : QAbstractButton(parent) {
    setText(text);
    setCheckable(true);
    setCursor(Qt::PointingHandCursor);
    setMinimumHeight(24);
    setFocusPolicy(Qt::TabFocus);
    connect(this, &QAbstractButton::toggled, this, [this](bool on) {
        StartAnimation(m_knobAnim, this, m_knob, on ? 1.0 : 0.0, 180, [this](qreal v) {
            m_knob = v;
            update();
        });
    });
}

QSize ToggleSwitch::sizeHint() const {
    const QFontMetrics metrics(font());
    return QSize(metrics.horizontalAdvance(text()) + 46, 24);
}

void ToggleSwitch::enterEvent(QEnterEvent*) {
    StartAnimation(m_hoverAnim, this, m_hover, 1.0, 130, [this](qreal v) {
        m_hover = v;
        update();
    });
}

void ToggleSwitch::leaveEvent(QEvent*) {
    StartAnimation(m_hoverAnim, this, m_hover, 0.0, 160, [this](qreal v) {
        m_hover = v;
        update();
    });
}

void ToggleSwitch::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const qreal trackW = 34.0;
    const qreal trackH = 18.0;
    const QRectF track(0.5, (height() - trackH) / 2.0, trackW, trackH);

    painter.setPen(QPen(Mix(kLineStrong, kInk, m_knob), 1.0));
    painter.setBrush(Mix(kLine, kInk, m_knob));
    painter.drawRoundedRect(track, trackH / 2.0, trackH / 2.0);

    const qreal knobX = track.left() + 3.0 + 16.0 * m_knob;
    painter.setPen(Qt::NoPen);
    painter.setBrush(Mix(kInkSoft, kOnAccent, m_knob));
    painter.drawEllipse(QRectF(knobX, (height() - 12.0) / 2.0, 12.0, 12.0));

    QFont f = font();
    painter.setFont(f);
    painter.setPen(Mix(kInkSoft, kInk, std::max(m_hover * 0.8, m_knob)));
    const QRectF label(track.right() + 10, 0, width() - track.right() - 10, height());
    painter.drawText(label, Qt::AlignLeft | Qt::AlignVCenter, text());

    if (hasFocus()) {
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(QColor(250, 250, 251, 120), 1.0, Qt::DashLine));
        painter.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 7, 7);
    }
}

// ---------------------------------------------------------------------------
// SmoothSlider
// ---------------------------------------------------------------------------

SmoothSlider::SmoothSlider(QWidget* parent) : QWidget(parent) {
    setMinimumHeight(22);
    setFocusPolicy(Qt::StrongFocus);
    setCursor(Qt::PointingHandCursor);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

void SmoothSlider::setRange(int minimum, int maximum) {
    m_minimum = minimum;
    m_maximum = std::max(minimum + 1, maximum);
    setValue(m_value);
}

void SmoothSlider::setValue(int value) {
    const int clamped = std::clamp(value, m_minimum, m_maximum);
    if (clamped == m_value) {
        return;
    }
    m_value = clamped;
    update();
}

void SmoothSlider::enterEvent(QEnterEvent*) {
    StartAnimation(m_hoverAnim, this, m_hover, 1.0, 130, [this](qreal v) {
        m_hover = v;
        update();
    });
}

void SmoothSlider::leaveEvent(QEvent*) {
    StartAnimation(m_hoverAnim, this, m_hover, 0.0, 160, [this](qreal v) {
        m_hover = v;
        update();
    });
}

void SmoothSlider::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const qreal padding = 9.0;
    const qreal trackHeight = 4.0;
    const qreal left = padding;
    const qreal right = width() - padding;
    const qreal centerY = height() / 2.0;
    const QRectF track(left, centerY - trackHeight / 2.0, right - left, trackHeight);

    painter.setPen(Qt::NoPen);
    painter.setBrush(kLine);
    painter.drawRoundedRect(track, trackHeight / 2.0, trackHeight / 2.0);

    const qreal ratio = qreal(m_value - m_minimum) / qreal(m_maximum - m_minimum);
    const qreal x = left + (right - left) * ratio;
    if (x > left + 1) {
        const QRectF filled(track.left(), track.top(), x - track.left(), track.height());
        painter.setBrush(kInk);
        painter.drawRoundedRect(filled, trackHeight / 2.0, trackHeight / 2.0);
    }

    const qreal radius = 5.5 + 1.5 * m_hover;
    painter.setPen(QPen(Mix(kMuted, kInk, m_hover), 1.6));
    painter.setBrush(kOnAccent);
    painter.drawEllipse(QPointF(x, centerY), radius, radius);

    if (hasFocus()) {
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(QColor(250, 250, 251, 120), 1.0, Qt::DashLine));
        painter.drawEllipse(QPointF(x, centerY), radius + 3.0, radius + 3.0);
    }
}

void SmoothSlider::mousePressEvent(QMouseEvent* event) {
    setFocus();
    m_dragging = true;
    ApplyMouse(event->position().x());
}

void SmoothSlider::mouseMoveEvent(QMouseEvent* event) {
    if (m_dragging) {
        ApplyMouse(event->position().x());
    }
}

void SmoothSlider::mouseReleaseEvent(QMouseEvent* event) {
    if (m_dragging) {
        ApplyMouse(event->position().x());
        m_dragging = false;
    }
}

void SmoothSlider::wheelEvent(QWheelEvent* event) {
    const int step = (event->modifiers() & Qt::ShiftModifier) ? 10 : 1;
    SetAndNotify(m_value + (event->angleDelta().y() > 0 ? step : -step));
}

void SmoothSlider::keyPressEvent(QKeyEvent* event) {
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

void SmoothSlider::ApplyMouse(qreal mouseX) {
    const qreal left = 9.0;
    const qreal right = std::max<qreal>(left + 1, width() - 9.0);
    const qreal clamped = std::clamp(mouseX, left, right);
    const int raw = m_minimum + int(std::lround((m_maximum - m_minimum) * (clamped - left) /
                                                (right - left)));
    SetAndNotify(raw);
}

void SmoothSlider::SetAndNotify(int value) {
    const int clamped = std::clamp(value, m_minimum, m_maximum);
    if (clamped == m_value) {
        return;
    }
    m_value = clamped;
    update();
    emit valueChanged(m_value);
}

// ---------------------------------------------------------------------------
// SegmentedTabs
// ---------------------------------------------------------------------------

SegmentedTabs::SegmentedTabs(const QStringList& items, int height, QWidget* parent)
    : QWidget(parent), m_items(items) {
    setFixedHeight(height);
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::TabFocus);
    m_anim = new QPropertyAnimation(this, "indicator", this);
    m_anim->setDuration(220);
    m_anim->setEasingCurve(QEasingCurve::OutCubic);
}

void SegmentedTabs::setIndicator(qreal value) {
    m_indicator = value;
    update();
}

void SegmentedTabs::setDark(bool dark) {
    m_dark = dark;
    update();
}

void SegmentedTabs::setCurrentIndex(int index, bool animate) {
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

void SegmentedTabs::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const QRectF box = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);

    const QColor trackColor = m_dark ? QColor(36, 36, 40) : kRaised;
    const QColor trackBorder = m_dark ? kPreviewLine : kLine;
    painter.setPen(QPen(trackBorder, 1.0));
    painter.setBrush(trackColor);
    painter.drawRoundedRect(box, 8, 8);

    const qreal gap = 3.0;
    const qreal segment = (box.width() - gap * 2) / qreal(std::max(1, int(m_items.size())));
    const QRectF pill(box.left() + gap + m_indicator * segment, box.top() + gap,
                      segment - gap, box.height() - gap * 2);
    painter.setPen(Qt::NoPen);
    painter.setBrush(m_dark ? kSurface : kInk);
    painter.drawRoundedRect(pill, 6, 6);

    QFont f = font();
    f.setWeight(QFont::DemiBold);
    painter.setFont(f);
    for (int i = 0; i < m_items.size(); ++i) {
        const QRectF item(box.left() + gap + i * segment, box.top(), segment - gap,
                          box.height());
        const qreal selected = 1.0 - std::min<qreal>(1.0, std::fabs(m_indicator - i));
        painter.setPen(m_dark ? Mix(kPreviewText, kInk, selected) : Mix(kMuted, kOnAccent, selected));
        painter.drawText(item, Qt::AlignCenter, m_items[i]);
    }

    if (hasFocus()) {
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(QColor(250, 250, 251, 120), 1.0, Qt::DashLine));
        painter.drawRoundedRect(box.adjusted(3, 3, -3, -3), 6, 6);
    }
}

void SegmentedTabs::mousePressEvent(QMouseEvent* event) {
    const int count = std::max(1, int(m_items.size()));
    const qreal segment = width() / qreal(count);
    const int index = std::clamp(int(event->position().x() / segment), 0, count - 1);
    setFocus();
    setCurrentIndex(index);
}

void SegmentedTabs::keyPressEvent(QKeyEvent* event) {
    if (event->key() == Qt::Key_Left) {
        setCurrentIndex(m_current - 1);
    } else if (event->key() == Qt::Key_Right) {
        setCurrentIndex(m_current + 1);
    } else {
        QWidget::keyPressEvent(event);
    }
}

// ---------------------------------------------------------------------------
// TextLink
// ---------------------------------------------------------------------------

TextLink::TextLink(const QString& text, QWidget* parent) : QAbstractButton(parent) {
    setText(text);
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::NoFocus);
    QFont f = font();
    f.setPointSizeF(std::max(7.0, f.pointSizeF() - 0.5));
    setFont(f);
    setFixedHeight(18);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
}

QSize TextLink::sizeHint() const {
    return QSize(fontMetrics().horizontalAdvance(text()) + 4, 18);
}

void TextLink::enterEvent(QEnterEvent*) {
    StartAnimation(m_hoverAnim, this, m_hover, 1.0, 130, [this](qreal v) {
        m_hover = v;
        update();
    });
}

void TextLink::leaveEvent(QEvent*) {
    StartAnimation(m_hoverAnim, this, m_hover, 0.0, 160, [this](qreal v) {
        m_hover = v;
        update();
    });
}

void TextLink::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setFont(font());
    painter.setPen(Mix(kMuted, kInk, m_hover));
    painter.drawText(rect(), Qt::AlignLeft | Qt::AlignVCenter, text());
    if (m_hover > 0.01) {
        painter.setPen(QPen(Mix(kMuted, kInk, m_hover), 1.0));
        const int w = fontMetrics().horizontalAdvance(text());
        painter.drawLine(QPointF(0, height() - 2), QPointF(w, height() - 2));
    }
}

// ---------------------------------------------------------------------------
// StatusDot
// ---------------------------------------------------------------------------

StatusDot::StatusDot(QWidget* parent) : QWidget(parent) {
    setFixedSize(12, 12);
    m_anim = new QPropertyAnimation(this, "pulse", this);
    m_anim->setDuration(1700);
    m_anim->setStartValue(0.0);
    m_anim->setEndValue(1.0);
    m_anim->setLoopCount(-1);
    m_anim->setEasingCurve(QEasingCurve::InOutSine);
    connect(m_anim, &QPropertyAnimation::valueChanged, this, [this] { update(); });
}

void StatusDot::setColor(const QColor& color, bool pulse) {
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

void StatusDot::setPulse(qreal value) {
    m_pulse = value;
    update();
}

void StatusDot::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    QColor glow = m_color;
    glow.setAlphaF(0.14 + 0.22 * (1.0 - m_pulse));
    painter.setPen(Qt::NoPen);
    painter.setBrush(glow);
    painter.drawEllipse(rect());
    painter.setBrush(m_color);
    painter.drawEllipse(QRectF(rect()).center(), 3.0, 3.0);
}

// ---------------------------------------------------------------------------
// DragArea
// ---------------------------------------------------------------------------

void DragArea::mousePressEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton) {
        if (QWindow* handle = window()->windowHandle()) {
            handle->startSystemMove();
        }
    }
}

}  // namespace ui
