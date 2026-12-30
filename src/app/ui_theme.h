#pragma once

#include <QColor>
#include <QPainter>
#include <QRectF>
#include <QString>
#include <QVariantAnimation>

#include <functional>

class QMimeData;
class QObject;

// Tema scuro di ReCrosshair: nero e grigio con dettagli bianchi.
// Le anteprime usano un nero più profondo per far vedere bene il mirino.
namespace ui {

inline const QColor kCanvas(15, 15, 17);
inline const QColor kSurface(24, 24, 27);
inline const QColor kSidebar(12, 12, 14);
inline const QColor kRaised(34, 34, 38);
inline const QColor kLine(44, 44, 48);
inline const QColor kLineSoft(32, 32, 36);
inline const QColor kLineStrong(70, 70, 76);
inline const QColor kInk(250, 250, 251);
inline const QColor kInkSoft(212, 212, 216);
inline const QColor kMuted(161, 161, 170);
inline const QColor kFaint(113, 113, 122);
// Testo e icone sopra i dettagli bianchi (pulsanti primari, voce attiva, pastiglie).
inline const QColor kOnAccent(15, 15, 17);
inline const QColor kPreviewBg(11, 11, 13);
inline const QColor kPreviewGrid(26, 26, 30);
inline const QColor kPreviewLine(54, 54, 58);
inline const QColor kPreviewText(161, 161, 170);

// Il tema è monocromatico: anche gli avvisi restano bianchi.
inline const QColor kError(250, 250, 251);
inline const QColor kAccent(250, 250, 251);

QColor Mix(const QColor& a, const QColor& b, qreal t);

// Disegna un'icona SVG da :/icons/<name>.svg, colorata con `color`.
void DrawIcon(QPainter& painter, const QString& name, const QRectF& rect, const QColor& color);

// Animazione breve con easing OutCubic. Ferma e sostituisce quella precedente.
void StartAnimation(QVariantAnimation*& anim, QObject* owner, qreal from, qreal to, int ms,
                    std::function<void(qreal)> apply);

bool IsImagePath(const QString& path);
bool FirstImagePathFromMime(const QMimeData* mime, QString* path);

}  // namespace ui
