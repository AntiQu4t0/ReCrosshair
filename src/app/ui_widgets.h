#pragma once

#include <QAbstractButton>
#include <QColor>
#include <QFont>
#include <QImage>
#include <QLabel>
#include <QString>
#include <QStringList>
#include <QVariantAnimation>
#include <QWidget>

#include "app/ui_theme.h"

class QDragEnterEvent;
class QDragLeaveEvent;
class QDropEvent;
class QEnterEvent;
class QKeyEvent;
class QMouseEvent;
class QPaintEvent;
class QPropertyAnimation;
class QResizeEvent;
class QVBoxLayout;
class QWheelEvent;

namespace ui {

// ---------------------------------------------------------------------------
// Contenitori
// ---------------------------------------------------------------------------

// Cornice della finestra: sfondo scuro e bordo, con angoli arrotondati.
class Frame : public QWidget {
public:
    explicit Frame(QWidget* parent = nullptr) : QWidget(parent) {}
protected:
    void paintEvent(QPaintEvent* event) override;
};

// Riquadro scuro con bordo sottile.
class Card : public QWidget {
public:
    explicit Card(QWidget* parent = nullptr);
    QVBoxLayout* body() const { return m_layout; }
protected:
    void paintEvent(QPaintEvent* event) override;
private:
    QVBoxLayout* m_layout = nullptr;
};

// ---------------------------------------------------------------------------
// Pulsanti
// ---------------------------------------------------------------------------

class GlowButton : public QAbstractButton {
    Q_OBJECT
public:
    enum Kind { Primary, Secondary };

    explicit GlowButton(const QString& text, Kind kind = Secondary,
                        const QString& icon = QString(), QWidget* parent = nullptr);

    void setKind(Kind kind);
    void setSwatch(const QColor& color);
    void setIconName(const QString& icon);
    QSize sizeHint() const override;

protected:
    void enterEvent(QEnterEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void paintEvent(QPaintEvent* event) override;

private:
    Kind m_kind;
    QString m_icon;
    QColor m_swatch;
    bool m_hasSwatch = false;
    qreal m_hover = 0.0;
    QVariantAnimation* m_hoverAnim = nullptr;
};

// Pulsante quadro con sola icona SVG (rinomina, elimina, ...).
class IconBtn : public QAbstractButton {
    Q_OBJECT
public:
    explicit IconBtn(const QString& icon, const QString& tooltip, bool strongHover = false,
                     QWidget* parent = nullptr);
    void setIconName(const QString& icon);
    QSize sizeHint() const override;

protected:
    void enterEvent(QEnterEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void paintEvent(QPaintEvent* event) override;

private:
    QString m_icon;
    bool m_strong = false;
    qreal m_hover = 0.0;
    QVariantAnimation* m_hoverAnim = nullptr;
};

// Pulsanti della barra del titolo: riduci a icona e chiudi.
class WindowButton : public QAbstractButton {
    Q_OBJECT
public:
    enum Kind { Minimize, Close };

    explicit WindowButton(Kind kind, QWidget* parent = nullptr);

protected:
    void enterEvent(QEnterEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void paintEvent(QPaintEvent* event) override;

private:
    Kind m_kind;
    qreal m_hover = 0.0;
    QVariantAnimation* m_hoverAnim = nullptr;
};

// Voce del pannello laterale con icona SVG, testo e contatore facoltativo.
class NavButton : public QAbstractButton {
    Q_OBJECT
public:
    explicit NavButton(const QString& icon, const QString& text, QWidget* parent = nullptr);

    void setActive(bool active);
    bool isActive() const { return m_active; }
    void setBadge(int count);
    QSize sizeHint() const override;

protected:
    void enterEvent(QEnterEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void paintEvent(QPaintEvent* event) override;

private:
    QString m_icon;
    bool m_active = false;
    int m_badge = 0;
    qreal m_hover = 0.0;
    QVariantAnimation* m_hoverAnim = nullptr;
};

// Scheda selezionabile (modalità overlay esterna / iniettata).
class ChoiceTile : public QAbstractButton {
    Q_OBJECT
public:
    ChoiceTile(const QString& icon, const QString& title, const QString& subtitle,
               QWidget* parent = nullptr);

    void setOn(bool on);
    QSize sizeHint() const override;

protected:
    void enterEvent(QEnterEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void paintEvent(QPaintEvent* event) override;

private:
    void Animate(qreal target);

    QString m_icon;
    QString m_title;
    QString m_subtitle;
    qreal m_on = 0.0;
    qreal m_hover = 0.0;
    QVariantAnimation* m_onAnim = nullptr;
    QVariantAnimation* m_hoverAnim = nullptr;
};

// Interruttore on/off con etichetta.
class ToggleSwitch : public QAbstractButton {
    Q_OBJECT
public:
    explicit ToggleSwitch(const QString& text, QWidget* parent = nullptr);
    QSize sizeHint() const override;

protected:
    void enterEvent(QEnterEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void paintEvent(QPaintEvent* event) override;

private:
    qreal m_knob = 0.0;
    qreal m_hover = 0.0;
    QVariantAnimation* m_knobAnim = nullptr;
    QVariantAnimation* m_hoverAnim = nullptr;
};

// Slider orizzontale con animazione e tastiera.
class SmoothSlider : public QWidget {
    Q_OBJECT
public:
    explicit SmoothSlider(QWidget* parent = nullptr);

    void setRange(int minimum, int maximum);
    int value() const { return m_value; }
    void setValue(int value);

signals:
    void valueChanged(int value);

protected:
    void enterEvent(QEnterEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;

private:
    void ApplyMouse(qreal mouseX);
    void SetAndNotify(int value);

    int m_minimum = 0;
    int m_maximum = 100;
    int m_value = 0;
    bool m_dragging = false;
    qreal m_hover = 0.0;
    QVariantAnimation* m_hoverAnim = nullptr;
};

// Schede segmentate con indicatore animato (Codice/Immagine, zoom anteprima).
class SegmentedTabs : public QWidget {
    Q_OBJECT
    Q_PROPERTY(qreal indicator READ indicator WRITE setIndicator)

public:
    explicit SegmentedTabs(const QStringList& items, int height = 32, QWidget* parent = nullptr);

    int currentIndex() const { return m_current; }
    qreal indicator() const { return m_indicator; }
    void setIndicator(qreal value);
    void setCurrentIndex(int index, bool animate = true);
    void setDark(bool dark);

signals:
    void currentChanged(int index);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;

private:
    QStringList m_items;
    int m_current = 0;
    qreal m_indicator = 0.0;
    bool m_dark = false;
    QPropertyAnimation* m_anim = nullptr;
};

// Link di testo (per esempio al sito dell'autore o alle fonti).
class TextLink : public QAbstractButton {
    Q_OBJECT
public:
    explicit TextLink(const QString& text, QWidget* parent = nullptr);
    QSize sizeHint() const override;

protected:
    void enterEvent(QEnterEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void paintEvent(QPaintEvent* event) override;

private:
    qreal m_hover = 0.0;
    QVariantAnimation* m_hoverAnim = nullptr;
};

// Pallino di stato con pulsazione quando l'overlay è attivo.
class StatusDot : public QWidget {
    Q_OBJECT
    Q_PROPERTY(qreal pulse READ pulse WRITE setPulse)

public:
    explicit StatusDot(QWidget* parent = nullptr);

    void setColor(const QColor& color, bool pulse);
    qreal pulse() const { return m_pulse; }
    void setPulse(qreal value);

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    QColor m_color = kFaint;
    qreal m_pulse = 0.0;
    QPropertyAnimation* m_anim = nullptr;
};

// Area trascinabile per spostare la finestra senza cornice.
class DragArea : public QWidget {
public:
    explicit DragArea(QWidget* parent = nullptr) : QWidget(parent) {}
protected:
    void mousePressEvent(QMouseEvent* event) override;
};

// Zona di trascinamento per importare un'immagine.
class DropZone : public QWidget {
    Q_OBJECT
public:
    explicit DropZone(QWidget* parent = nullptr);

    void setFileName(const QString& name);

signals:
    void fileDropped(const QString& path);
    void browseRequested();

protected:
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dragLeaveEvent(QDragLeaveEvent* event) override;
    void dropEvent(QDropEvent* event) override;

private:
    QString m_fileName;
    bool m_dragActive = false;
    GlowButton* m_browse = nullptr;
};

// Etichetta su una riga che accorcia il testo con "..." se non ci sta.
class ElidedLabel : public QLabel {
public:
    ElidedLabel(const QString& text, const QColor& color, const QFont& font,
                QWidget* parent = nullptr);
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    QColor m_color;
};

// Scheda di un crosshair salvato nella Libreria.
class PresetCard : public QWidget {
    Q_OBJECT
public:
    PresetCard(const QString& name, const QString& meta, const QImage& preview,
               bool missingImage, QWidget* parent = nullptr);

signals:
    void loadRequested();
    void renameRequested();
    void deleteRequested();

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    QWidget* m_thumb = nullptr;
    ElidedLabel* m_name = nullptr;
    QLabel* m_meta = nullptr;
    GlowButton* m_load = nullptr;
    IconBtn* m_rename = nullptr;
    IconBtn* m_delete = nullptr;
};

// Anteprima grande del mirino, con griglia e zoom 1:1 / 2x / 4x.
class PreviewPanel : public QWidget {
public:
    explicit PreviewPanel(QWidget* parent = nullptr);

    void setImage(const QImage& image);
    void setDescription(const QString& text);
    void setEmptyText(const QString& text);
    void setReference(const QString& text);

protected:
    void resizeEvent(QResizeEvent* event) override;
    void paintEvent(QPaintEvent* event) override;

private:
    QImage m_image;
    QString m_description;
    QString m_empty = QStringLiteral("No active lines");
    QString m_reference;
    qreal m_opacity = 1.0;
    int m_zoom = 1;
    QVariantAnimation* m_fade = nullptr;
    SegmentedTabs* m_zoomTabs = nullptr;
};

}  // namespace ui
