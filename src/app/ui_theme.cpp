#include "app/ui_theme.h"

#include <QFile>
#include <QFileInfo>
#include <QMimeData>
#include <QSet>
#include <QSvgRenderer>
#include <QUrl>
#include <QVariant>

#include <algorithm>
#include <cmath>

namespace ui {

QColor Mix(const QColor& a, const QColor& b, qreal t) {
    const qreal k = std::clamp(t, 0.0, 1.0);
    return QColor(int(std::lround(a.red() + (b.red() - a.red()) * k)),
                  int(std::lround(a.green() + (b.green() - a.green()) * k)),
                  int(std::lround(a.blue() + (b.blue() - a.blue()) * k)),
                  int(std::lround(a.alpha() + (b.alpha() - a.alpha()) * k)));
}

void DrawIcon(QPainter& painter, const QString& name, const QRectF& rect, const QColor& color) {
    if (name.isEmpty() || rect.isEmpty()) {
        return;
    }
    QFile file(QStringLiteral(":/icons/%1.svg").arg(name));
    if (!file.open(QIODevice::ReadOnly)) {
        return;
    }
    QByteArray svg = file.readAll();
    svg.replace("currentColor", color.name(QColor::HexRgb).toUtf8());
    QSvgRenderer renderer(svg);
    if (!renderer.isValid()) {
        return;
    }
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);
    renderer.render(&painter, rect);
    painter.restore();
}

void StartAnimation(QVariantAnimation*& anim, QObject* owner, qreal from, qreal to, int ms,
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

bool IsImagePath(const QString& path) {
    const QString suffix = QFileInfo(path).suffix().toLower();
    static const QSet<QString> kExtensions = {QStringLiteral("png"), QStringLiteral("jpg"),
                                              QStringLiteral("jpeg"), QStringLiteral("bmp"),
                                              QStringLiteral("gif"), QStringLiteral("tif"),
                                              QStringLiteral("tiff")};
    return kExtensions.contains(suffix);
}

bool FirstImagePathFromMime(const QMimeData* mime, QString* path) {
    if (!mime || !mime->hasUrls()) {
        return false;
    }
    for (const QUrl& url : mime->urls()) {
        if (!url.isLocalFile()) {
            continue;
        }
        const QString local = url.toLocalFile();
        if (IsImagePath(local)) {
            if (path) {
                *path = local;
            }
            return true;
        }
    }
    return false;
}

}  // namespace ui
