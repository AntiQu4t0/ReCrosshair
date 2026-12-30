#include "app/ui_widgets.h"

#include <QDragEnterEvent>
#include <QDragLeaveEvent>
#include <QDropEvent>
#include <QFontMetrics>
#include <QHBoxLayout>
#include <QPainter>
#include <QPainterPath>
#include <QResizeEvent>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace ui {
namespace {

// Miniatura del mirino dentro una scheda della Libreria.
class PreviewThumb : public QWidget {
public:
    PreviewThumb(const QImage& image, bool missing, QWidget* parent = nullptr)
        : QWidget(parent), m_image(image), m_missing(missing) {
        setFixedHeight(124);
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const QRectF box = rect();
        QPainterPath clip;
        clip.addRoundedRect(box, 10, 10);
        painter.fillPath(clip, kPreviewBg);
        painter.save();
        painter.setClipPath(clip);

        const QPointF center = box.center();
        painter.setPen(QPen(kPreviewGrid, 1.0));
        for (int i = -10; i <= 10; ++i) {
            if (i == 0) {
                continue;
            }
            const qreal x = center.x() + i * 24.0;
            if (x > box.left() && x < box.right()) {
                painter.drawLine(QPointF(x, box.top()), QPointF(x, box.bottom()));
            }
            const qreal y = center.y() + i * 24.0;
            if (y > box.top() && y < box.bottom()) {
                painter.drawLine(QPointF(box.left(), y), QPointF(box.right(), y));
            }
        }
        painter.setPen(QPen(kPreviewLine, 1.0));
        painter.drawLine(QPointF(box.left(), center.y()), QPointF(box.right(), center.y()));
        painter.drawLine(QPointF(center.x(), box.top()), QPointF(center.x(), box.bottom()));
        painter.setPen(QPen(QColor(250, 250, 251, 55), 1.0));
        painter.drawLine(QPointF(center.x() - 7, center.y()), QPointF(center.x() + 7, center.y()));
        painter.drawLine(QPointF(center.x(), center.y() - 7), QPointF(center.x(), center.y() + 7));

        QFont small = font();
        small.setPointSizeF(std::max(7.0, small.pointSizeF() - 1.2));
        painter.setFont(small);
        painter.setPen(kPreviewText);

        if (m_missing) {
            painter.drawText(box, Qt::AlignCenter, QStringLiteral("Image not found"));
        } else if (m_image.isNull()) {
            painter.drawText(box, Qt::AlignCenter, QStringLiteral("No active lines"));
        } else {
            const QRectF available = box.adjusted(20, 16, -20, -16);
            qreal scale = std::min(available.width() / m_image.width(),
                                   available.height() / m_image.height());
            scale = std::clamp(scale, 1.0, 4.0);
            QSizeF target(m_image.width() * scale, m_image.height() * scale);
            if (target.width() > available.width() || target.height() > available.height()) {
                target.scale(available.size(), Qt::KeepAspectRatio);
            }
            const QRectF targetRect(center.x() - target.width() / 2.0,
                                    center.y() - target.height() / 2.0, target.width(),
                                    target.height());
            painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
            painter.drawImage(targetRect, m_image);
        }
        painter.restore();
    }

private:
    QImage m_image;
    bool m_missing = false;
};

}  // namespace

// ---------------------------------------------------------------------------
// ElidedLabel
// ---------------------------------------------------------------------------

ElidedLabel::ElidedLabel(const QString& text, const QColor& color, const QFont& font,
                         QWidget* parent)
    : QLabel(text, parent), m_color(color) {
    setFont(font);
    setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    setFixedHeight(QFontMetrics(font).height() + 2);
    setAttribute(Qt::WA_TransparentForMouseEvents, true);
}

QSize ElidedLabel::sizeHint() const {
    return QSize(60, height());
}

QSize ElidedLabel::minimumSizeHint() const {
    return QSize(20, height());
}

void ElidedLabel::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setFont(font());
    painter.setPen(m_color);
    painter.drawText(rect(), Qt::AlignLeft | Qt::AlignVCenter,
                     fontMetrics().elidedText(text(), Qt::ElideRight, width()));
}

// ---------------------------------------------------------------------------
// DropZone
// ---------------------------------------------------------------------------

DropZone::DropZone(QWidget* parent) : QWidget(parent) {
    setAcceptDrops(true);
    setFixedHeight(122);
    m_browse = new GlowButton(QStringLiteral("Browse..."), GlowButton::Secondary,
                              QString(), this);
    m_browse->setFixedSize(104, 28);
    QFont browseFont = m_browse->font();
    browseFont.setPointSizeF(std::max(7.0, browseFont.pointSizeF() - 0.5));
    m_browse->setFont(browseFont);
    connect(m_browse, &QAbstractButton::clicked, this, &DropZone::browseRequested);
}

void DropZone::setFileName(const QString& name) {
    m_fileName = name;
    update();
}

void DropZone::resizeEvent(QResizeEvent*) {
    if (m_browse) {
        m_browse->move((width() - m_browse->width()) / 2,
                       height() - 12 - m_browse->height());
    }
}

void DropZone::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const QRectF box = QRectF(rect()).adjusted(1.0, 1.0, -1.0, -1.0);
    painter.setPen(m_dragActive ? QPen(kInk, 1.4) : QPen(kLineStrong, 1.0, Qt::DashLine));
    painter.setBrush(m_dragActive ? kRaised : kSidebar);
    painter.drawRoundedRect(box, 10, 10);

    const qreal cx = width() / 2.0;
    DrawIcon(painter, QStringLiteral("image"), QRectF(cx - 11, 11, 22, 22),
             m_dragActive ? kInk : kMuted);

    QFont titleFont = font();
    titleFont.setWeight(QFont::DemiBold);
    painter.setFont(titleFont);
    painter.setPen(kInk);
    painter.drawText(QRectF(8, 39, width() - 16, 18), Qt::AlignCenter,
                     QStringLiteral("Drop an image here"));

    QFont subFont = font();
    subFont.setPointSizeF(std::max(7.0, subFont.pointSizeF() - 1.3));
    painter.setFont(subFont);
    painter.setPen(kMuted);
    const QString subtitle =
        m_fileName.isEmpty()
            ? QStringLiteral("PNG, JPG, BMP, GIF, TIFF")
            : QFontMetrics(subFont).elidedText(m_fileName, Qt::ElideMiddle, width() - 24);
    painter.drawText(QRectF(12, 57, width() - 24, 16), Qt::AlignCenter, subtitle);
}

void DropZone::dragEnterEvent(QDragEnterEvent* event) {
    QString path;
    if (FirstImagePathFromMime(event->mimeData(), &path)) {
        event->acceptProposedAction();
        m_dragActive = true;
        update();
    } else {
        event->ignore();
    }
}

void DropZone::dragLeaveEvent(QDragLeaveEvent*) {
    m_dragActive = false;
    update();
}

void DropZone::dropEvent(QDropEvent* event) {
    QString path;
    if (FirstImagePathFromMime(event->mimeData(), &path)) {
        event->acceptProposedAction();
        m_dragActive = false;
        update();
        emit fileDropped(path);
    } else {
        event->ignore();
    }
}

// ---------------------------------------------------------------------------
// PresetCard
// ---------------------------------------------------------------------------

PresetCard::PresetCard(const QString& name, const QString& meta, const QImage& preview,
                       bool missingImage, QWidget* parent)
    : QWidget(parent) {
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setFixedHeight(234);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(12, 12, 12, 12);
    layout->setSpacing(4);

    m_thumb = new PreviewThumb(preview, missingImage, this);
    layout->addWidget(m_thumb);
    layout->addSpacing(2);

    QFont nameFont = font();
    nameFont.setPointSizeF(nameFont.pointSizeF() + 0.5);
    nameFont.setWeight(QFont::DemiBold);
    m_name = new ElidedLabel(name, kInk, nameFont, this);
    m_name->setToolTip(name);
    layout->addWidget(m_name);

    QFont metaFont = font();
    metaFont.setPointSizeF(std::max(7.0, metaFont.pointSizeF() - 1.5));
    m_meta = new QLabel(meta, this);
    m_meta->setFont(metaFont);
    m_meta->setStyleSheet(
        QStringLiteral("color: %1; background: transparent;").arg(kMuted.name()));
    layout->addWidget(m_meta);

    auto* row = new QHBoxLayout;
    row->setContentsMargins(0, 2, 0, 0);
    row->setSpacing(6);
    m_load = new GlowButton(QStringLiteral("Load"), GlowButton::Secondary);
    m_load->setFixedHeight(28);
    m_load->setMinimumWidth(84);
    QFont loadFont = m_load->font();
    loadFont.setPointSizeF(std::max(7.0, loadFont.pointSizeF() - 0.5));
    m_load->setFont(loadFont);
    m_rename = new IconBtn(QStringLiteral("pencil"), QStringLiteral("Rename"));
    m_rename->setFixedSize(28, 28);
    m_delete = new IconBtn(QStringLiteral("trash"), QStringLiteral("Delete"), true);
    m_delete->setFixedSize(28, 28);
    row->addWidget(m_load, 0, Qt::AlignLeft);
    row->addStretch(1);
    row->addWidget(m_rename, 0, Qt::AlignVCenter);
    row->addWidget(m_delete, 0, Qt::AlignVCenter);
    layout->addLayout(row);

    connect(m_load, &QAbstractButton::clicked, this, &PresetCard::loadRequested);
    connect(m_rename, &QAbstractButton::clicked, this, &PresetCard::renameRequested);
    connect(m_delete, &QAbstractButton::clicked, this, &PresetCard::deleteRequested);
}

void PresetCard::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const QRectF box = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    painter.setPen(QPen(kLine, 1.0));
    painter.setBrush(kSurface);
    painter.drawRoundedRect(box, 12, 12);
}

// ---------------------------------------------------------------------------
// PreviewPanel
// ---------------------------------------------------------------------------

PreviewPanel::PreviewPanel(QWidget* parent) : QWidget(parent) {
    setMinimumWidth(380);
    m_zoomTabs = new SegmentedTabs(
        {QStringLiteral("1:1"), QStringLiteral("2×"), QStringLiteral("4×")}, 24, this);
    m_zoomTabs->setFixedWidth(126);
    m_zoomTabs->setDark(true);
    QFont zoomFont = m_zoomTabs->font();
    zoomFont.setPointSizeF(std::max(7.0, zoomFont.pointSizeF() - 1.8));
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

void PreviewPanel::setImage(const QImage& image) {
    m_image = image;
    m_fade->stop();
    m_fade->start();
    update();
}

void PreviewPanel::setDescription(const QString& text) {
    m_description = text;
    update();
}

void PreviewPanel::setEmptyText(const QString& text) {
    m_empty = text;
    update();
}

void PreviewPanel::setReference(const QString& text) {
    m_reference = text;
    update();
}

void PreviewPanel::resizeEvent(QResizeEvent*) {
    if (m_zoomTabs) {
        m_zoomTabs->move(width() - 18 - m_zoomTabs->width(), 11);
    }
}

void PreviewPanel::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const QRectF panel = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);

    painter.setPen(QPen(kPreviewLine, 1.0));
    painter.setBrush(kPreviewBg);
    painter.drawRoundedRect(panel, 14, 14);

    painter.save();
    QPainterPath clip;
    clip.addRoundedRect(panel.adjusted(1, 1, -1, -1), 13, 13);
    painter.setClipPath(clip);

    const QPointF center(panel.center().x(), panel.center().y() + 6.0);
    painter.setPen(QPen(kPreviewGrid, 1.0));
    for (int i = -18; i <= 18; ++i) {
        if (i == 0) {
            continue;
        }
        const qreal x = center.x() + i * 44.0;
        painter.drawLine(QPointF(x, panel.top()), QPointF(x, panel.bottom()));
        const qreal y = center.y() + i * 44.0;
        painter.drawLine(QPointF(panel.left(), y), QPointF(panel.right(), y));
    }

    painter.setPen(QPen(kPreviewLine, 1.0));
    painter.drawLine(QPointF(panel.left(), center.y()), QPointF(panel.right(), center.y()));
    painter.drawLine(QPointF(center.x(), panel.top()), QPointF(center.x(), panel.bottom()));

    painter.setPen(QPen(QColor(250, 250, 251, 55), 1.1));
    painter.drawLine(QPointF(center.x() - 12, center.y()), QPointF(center.x() + 12, center.y()));
    painter.drawLine(QPointF(center.x(), center.y() - 12), QPointF(center.x(), center.y() + 12));

    if (!m_image.isNull()) {
        const QSizeF available(panel.width() - 80, panel.height() - 150);
        QSizeF target = QSizeF(m_image.size()) * qreal(m_zoom);
        if (target.width() > available.width() || target.height() > available.height()) {
            target = target.scaled(available, Qt::KeepAspectRatio);
        }
        const QRectF targetRect(center.x() - target.width() / 2.0,
                                center.y() - target.height() / 2.0, target.width(),
                                target.height());
        painter.setOpacity(m_opacity);
        painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
        painter.drawImage(targetRect, m_image);
        painter.setOpacity(1.0);
    } else {
        painter.setPen(kPreviewText);
        painter.drawText(panel, Qt::AlignCenter, m_empty);
    }

    QFont captionFont = font();
    captionFont.setPointSizeF(std::max(7.0, font().pointSizeF() - 0.8));
    captionFont.setWeight(QFont::DemiBold);
    captionFont.setLetterSpacing(QFont::AbsoluteSpacing, 0.5);
    painter.setFont(captionFont);
    painter.setPen(kPreviewText);
    painter.drawText(QRectF(panel.left() + 20, panel.top() + 12, 200, 22),
                     Qt::AlignLeft | Qt::AlignVCenter, QStringLiteral("Preview"));

    QFont footerFont = font();
    footerFont.setPointSizeF(std::max(7.0, font().pointSizeF() - 1.0));
    painter.setFont(footerFont);
    painter.setPen(kPreviewText);
    const QFontMetrics footerMetrics(footerFont);
    const QRectF footer(panel.left() + 20, panel.bottom() - 38, panel.width() - 40, 22);
    const int referenceWidth = footerMetrics.horizontalAdvance(m_reference);
    painter.drawText(footer, Qt::AlignRight | Qt::AlignVCenter, m_reference);
    const QRectF descriptionRect(footer.left(), footer.top(), footer.width() - referenceWidth - 16,
                                 footer.height());
    painter.drawText(descriptionRect, Qt::AlignLeft | Qt::AlignVCenter,
                     footerMetrics.elidedText(m_description, Qt::ElideRight,
                                              int(std::max<qreal>(0, descriptionRect.width()))));
    painter.restore();
}

}  // namespace ui
