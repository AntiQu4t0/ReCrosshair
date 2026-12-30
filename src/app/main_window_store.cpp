// Impostazioni, crosshair salvati (Libreria) e importazione delle immagini.

#include "app/main_window.h"
#include "app/ui_helpers.h"
#include "app/ui_theme.h"
#include "app/ui_widgets.h"

#include <QDir>
#include <QCryptographicHash>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLayoutItem>
#include <QLineEdit>
#include <QMessageBox>
#include <QPainter>
#include <QSettings>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>

using namespace ui;

namespace {

void ReadConfigValues(const QSettings& settings, mirino::CrosshairConfig* config) {
    const auto hexDefault = [](uint32_t color) {
        return QStringLiteral("%1").arg(color, 8, 16, QLatin1Char('0')).toUpper();
    };
    config->source = settings.value(QStringLiteral("source"), config->source).toInt();
    config->shape = settings.value(QStringLiteral("shape"), config->shape).toInt();
    config->color =
        settings.value(QStringLiteral("color"), hexDefault(config->color)).toString().toUInt(
            nullptr, 16);
    config->outlineColor =
        settings.value(QStringLiteral("outlineColor"), hexDefault(config->outlineColor))
            .toString()
            .toUInt(nullptr, 16);
    config->scale = settings.value(QStringLiteral("scale"), config->scale).toFloat();
    config->referenceHeight =
        settings.value(QStringLiteral("referenceHeight"), config->referenceHeight).toFloat();
    config->resolutionMode =
        settings.value(QStringLiteral("resolutionMode"), config->resolutionMode).toInt();
    config->tStyle = settings.value(QStringLiteral("tStyle"), config->tStyle).toInt();
    config->outline = settings.value(QStringLiteral("outline"), config->outline).toInt();
    config->outlineSize =
        settings.value(QStringLiteral("outlineSize"), config->outlineSize).toFloat();
    config->outlineHalf =
        settings.value(QStringLiteral("outlineHalf"), config->outlineHalf).toInt();
    config->outlineFixed =
        settings.value(QStringLiteral("outlineFixed"), config->outlineFixed).toInt();
    config->splitRatio =
        settings.value(QStringLiteral("splitRatio"), config->splitRatio).toFloat();
    config->dotEnabled = settings.value(QStringLiteral("dotEnabled"), config->dotEnabled).toInt();
    config->dotSize = settings.value(QStringLiteral("dotSize"), config->dotSize).toFloat();
    config->dotOpacity =
        settings.value(QStringLiteral("dotOpacity"), config->dotOpacity).toFloat();
    config->inner.enabled =
        settings.value(QStringLiteral("innerEnabled"), config->inner.enabled).toInt();
    config->inner.length =
        settings.value(QStringLiteral("innerLength"), config->inner.length).toFloat();
    config->inner.lengthVertical =
        settings.value(QStringLiteral("innerLengthV"), config->inner.lengthVertical).toFloat();
    config->inner.thickness =
        settings.value(QStringLiteral("innerThickness"), config->inner.thickness).toFloat();
    config->inner.gap = settings.value(QStringLiteral("innerGap"), config->inner.gap).toFloat();
    config->inner.opacity =
        settings.value(QStringLiteral("innerOpacity"), config->inner.opacity).toFloat();
    config->outer.enabled =
        settings.value(QStringLiteral("outerEnabled"), config->outer.enabled).toInt();
    config->outer.length =
        settings.value(QStringLiteral("outerLength"), config->outer.length).toFloat();
    config->outer.lengthVertical =
        settings.value(QStringLiteral("outerLengthV"), config->outer.lengthVertical).toFloat();
    config->outer.thickness =
        settings.value(QStringLiteral("outerThickness"), config->outer.thickness).toFloat();
    config->outer.gap = settings.value(QStringLiteral("outerGap"), config->outer.gap).toFloat();
    config->outer.opacity =
        settings.value(QStringLiteral("outerOpacity"), config->outer.opacity).toFloat();
    config->offsetX = settings.value(QStringLiteral("offsetX"), config->offsetX).toFloat();
    config->offsetY = settings.value(QStringLiteral("offsetY"), config->offsetY).toFloat();
    config->monitorIndex =
        settings.value(QStringLiteral("monitor"), config->monitorIndex).toInt();
    config->overlayMode =
        settings.value(QStringLiteral("overlayMode"), config->overlayMode).toInt();
    mirino::SetImagePath(
        config,
        settings
            .value(QStringLiteral("image"),
                   QString::fromStdWString(mirino::GetImagePath(*config)))
            .toString()
            .toStdWString());
}

void WriteConfigValues(QSettings& settings, const mirino::CrosshairConfig& config) {
    settings.setValue(QStringLiteral("source"), config.source);
    settings.setValue(QStringLiteral("shape"), config.shape);
    settings.setValue(QStringLiteral("color"),
                      QStringLiteral("%1").arg(config.color, 8, 16, QLatin1Char('0')).toUpper());
    settings.setValue(
        QStringLiteral("outlineColor"),
        QStringLiteral("%1").arg(config.outlineColor, 8, 16, QLatin1Char('0')).toUpper());
    settings.setValue(QStringLiteral("scale"), double(config.scale));
    settings.setValue(QStringLiteral("referenceHeight"), double(config.referenceHeight));
    settings.setValue(QStringLiteral("resolutionMode"), config.resolutionMode);
    settings.setValue(QStringLiteral("tStyle"), config.tStyle);
    settings.setValue(QStringLiteral("outline"), config.outline);
    settings.setValue(QStringLiteral("outlineSize"), double(config.outlineSize));
    settings.setValue(QStringLiteral("outlineHalf"), config.outlineHalf);
    settings.setValue(QStringLiteral("outlineFixed"), config.outlineFixed);
    settings.setValue(QStringLiteral("splitRatio"), double(config.splitRatio));
    settings.setValue(QStringLiteral("dotEnabled"), config.dotEnabled);
    settings.setValue(QStringLiteral("dotSize"), double(config.dotSize));
    settings.setValue(QStringLiteral("dotOpacity"), double(config.dotOpacity));
    settings.setValue(QStringLiteral("innerEnabled"), config.inner.enabled);
    settings.setValue(QStringLiteral("innerLength"), double(config.inner.length));
    settings.setValue(QStringLiteral("innerLengthV"), double(config.inner.lengthVertical));
    settings.setValue(QStringLiteral("innerThickness"), double(config.inner.thickness));
    settings.setValue(QStringLiteral("innerGap"), double(config.inner.gap));
    settings.setValue(QStringLiteral("innerOpacity"), double(config.inner.opacity));
    settings.setValue(QStringLiteral("outerEnabled"), config.outer.enabled);
    settings.setValue(QStringLiteral("outerLength"), double(config.outer.length));
    settings.setValue(QStringLiteral("outerLengthV"), double(config.outer.lengthVertical));
    settings.setValue(QStringLiteral("outerThickness"), double(config.outer.thickness));
    settings.setValue(QStringLiteral("outerGap"), double(config.outer.gap));
    settings.setValue(QStringLiteral("outerOpacity"), double(config.outer.opacity));
    settings.setValue(QStringLiteral("offsetX"), double(config.offsetX));
    settings.setValue(QStringLiteral("offsetY"), double(config.offsetY));
    settings.setValue(QStringLiteral("monitor"), config.monitorIndex);
    settings.setValue(QStringLiteral("overlayMode"), config.overlayMode);
    settings.setValue(QStringLiteral("image"),
                      QString::fromStdWString(mirino::GetImagePath(config)));
}

void SanitizeConfig(mirino::CrosshairConfig* config) {
    config->source = std::clamp(config->source, 0, 1);
    config->shape = std::clamp(config->shape, 0, 4);
    config->outlineHalf = std::clamp(config->outlineHalf, 0, 1);
    config->outlineFixed = std::clamp(config->outlineFixed, 0, 1);
    config->splitRatio = std::clamp(config->splitRatio, 0.0f, 1.0f);
    if (config->outlineFixed != 0 && config->outlineSize < 0.1f) {
        config->outlineSize = 1.0f;
    }
    config->resolutionMode = std::clamp(config->resolutionMode, 0, 1);
    config->overlayMode = std::clamp(config->overlayMode, 0, 1);
    config->monitorIndex = std::max(config->monitorIndex, 0);
    config->scale = std::clamp(config->scale, 0.25f, 3.0f);
    config->referenceHeight = std::clamp(config->referenceHeight, 240.0f, 4320.0f);
    config->magic = mirino::kConfigMagic;
    config->version = mirino::kConfigVersion;
}

QString SourceLabelForPreset(const SavedPreset& preset) {
    if (preset.config.source == mirino::kSourceImage) {
        return QStringLiteral("Image");
    }
    const QString code = preset.code.trimmed();
    if (code.startsWith(QStringLiteral("CSGO-"), Qt::CaseInsensitive)) {
        return QStringLiteral("CS:GO");
    }
    if (code.startsWith(QStringLiteral("CS"), Qt::CaseInsensitive)) {
        return QStringLiteral("CS2");
    }
    if (code.startsWith(QStringLiteral("0;")) || code.contains(QStringLiteral(";P;"))) {
        return QStringLiteral("VALORANT");
    }
    return QStringLiteral("Code");
}

QString ShapeLabel(int shape) {
    static const char* const kNames[] = {"Cross", "Circle", "Square", "Dot", "Quad"};
    return QString::fromUtf8(kNames[std::clamp(shape, 0, 4)]);
}

class EmptyIcon : public QWidget {
public:
    explicit EmptyIcon(QWidget* parent = nullptr) : QWidget(parent) { setFixedSize(56, 56); }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(Qt::NoPen);
        painter.setBrush(kRaised);
        painter.drawRoundedRect(QRectF(rect()), 14, 14);
        DrawIcon(painter, QStringLiteral("bookmark"), QRectF(16, 16, 24, 24), kInk);
    }
};

}  // namespace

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
    ReadConfigValues(settings, &m_config);
    m_codeText = settings.value(QStringLiteral("code")).toString();

    m_presets.clear();
    const int count = settings.beginReadArray(QStringLiteral("crosshairs"));
    for (int i = 0; i < count; ++i) {
        settings.setArrayIndex(i);
        SavedPreset preset;
        preset.name = settings.value(QStringLiteral("name")).toString().trimmed();
        preset.code = settings.value(QStringLiteral("code")).toString();
        mirino::DefaultConfig(&preset.config);
        ReadConfigValues(settings, &preset.config);
        if (preset.name.isEmpty()) {
            continue;
        }
        SanitizeConfig(&preset.config);
        m_presets.push_back(preset);
    }
    settings.endArray();
    settings.endGroup();

    SanitizeConfig(&m_config);
}

void MainWindow::SaveSettings() const {
    const QString path = SettingsPath();
    if (path.isEmpty()) {
        return;
    }
    QSettings settings(path, QSettings::IniFormat);
    settings.beginGroup(QStringLiteral("recrosshair"));
    WriteConfigValues(settings, m_config);
    settings.setValue(QStringLiteral("code"), m_codeText);
    settings.endGroup();
}

void MainWindow::SavePresets() const {
    const QString path = SettingsPath();
    if (path.isEmpty()) {
        return;
    }
    QSettings settings(path, QSettings::IniFormat);
    settings.beginGroup(QStringLiteral("recrosshair"));
    settings.remove(QStringLiteral("crosshairs"));
    settings.beginWriteArray(QStringLiteral("crosshairs"));
    for (int i = 0; i < int(m_presets.size()); ++i) {
        const SavedPreset& preset = m_presets[size_t(i)];
        settings.setArrayIndex(i);
        settings.setValue(QStringLiteral("name"), preset.name);
        settings.setValue(QStringLiteral("code"), preset.code);
        WriteConfigValues(settings, preset.config);
    }
    settings.endArray();
    settings.endGroup();
}

void MainWindow::ScheduleSave() {
    if (m_saveTimer) {
        m_saveTimer->start();
    }
}

// ---------------------------------------------------------------------------
// Libreria
// ---------------------------------------------------------------------------

int MainWindow::FindPresetIndex(const QString& name) const {
    for (int i = 0; i < int(m_presets.size()); ++i) {
        if (m_presets[size_t(i)].name.compare(name, Qt::CaseInsensitive) == 0) {
            return i;
        }
    }
    return -1;
}

QImage MainWindow::RenderPresetPreview(const SavedPreset& preset, bool* missingImage) const {
    if (missingImage) {
        *missingImage = false;
    }
    mirino::Bitmap bitmap;
    if (preset.config.source == mirino::kSourceImage) {
        const std::wstring path = mirino::GetImagePath(preset.config);
        const mirino::Bitmap image =
            path.empty() ? mirino::Bitmap{} : mirino::LoadImageFile(path);
        if (image.Empty()) {
            if (missingImage) {
                *missingImage = true;
            }
            return {};
        }
        bitmap = mirino::RenderImageOverlay(image, preset.config, 1080);
    } else {
        bitmap = mirino::RenderOverlay(preset.config, 1080);
    }
    return ToQImage(bitmap);
}

void MainWindow::UpdateLibraryBadge() {
    if (m_nav[1]) {
        m_nav[1]->setBadge(int(m_presets.size()));
    }
}

void MainWindow::RefreshLibrary() {
    if (!m_libraryGrid) {
        return;
    }
    while (QLayoutItem* item = m_libraryGrid->takeAt(0)) {
        if (QWidget* widget = item->widget()) {
            widget->hide();
            widget->setParent(nullptr);
            widget->deleteLater();
        }
        delete item;
    }

    if (m_presets.empty()) {
        auto* empty = new QWidget;
        auto* layout = new QVBoxLayout(empty);
        layout->setContentsMargins(0, 52, 0, 0);
        layout->setSpacing(6);
        layout->setAlignment(Qt::AlignHCenter | Qt::AlignTop);
        layout->addWidget(new EmptyIcon, 0, Qt::AlignHCenter);
        layout->addSpacing(6);
        auto* title = Label(QStringLiteral("No saved crosshairs"), kInk, 12, QFont::DemiBold);
        title->setAlignment(Qt::AlignHCenter);
        layout->addWidget(title);
        auto* body = Label(
            QStringLiteral("Open Crosshair, pick a crosshair and press Save: you will find "
                           "it here, ready to load."),
            kMuted, 9);
        body->setAlignment(Qt::AlignHCenter);
        body->setWordWrap(true);
        body->setMaximumWidth(340);
        layout->addWidget(body, 0, Qt::AlignHCenter);
        layout->addSpacing(6);
        auto* open = new GlowButton(QStringLiteral("Open Crosshair"), GlowButton::Primary,
                                    QStringLiteral("arrow-right"));
        connect(open, &QAbstractButton::clicked, this, [this] { selectTab(0); });
        layout->addWidget(open, 0, Qt::AlignHCenter);
        m_libraryGrid->addWidget(empty, 0, 0, 1, 3, Qt::AlignHCenter | Qt::AlignTop);
        return;
    }

    constexpr int kColumns = 3;
    for (int i = 0; i < int(m_presets.size()); ++i) {
        const SavedPreset& preset = m_presets[size_t(i)];
        bool missing = false;
        const QImage preview = RenderPresetPreview(preset, &missing);
        const QString meta = QStringLiteral("%1 · %2")
                                 .arg(SourceLabelForPreset(preset),
                                      ShapeLabel(preset.config.shape));
        auto* card = new PresetCard(preset.name, meta, preview, missing);
        const QString name = preset.name;
        connect(card, &PresetCard::loadRequested, this, [this, name] { LoadPreset(name); });
        connect(card, &PresetCard::renameRequested, this, [this, name] { RenamePreset(name); });
        connect(card, &PresetCard::deleteRequested, this, [this, name] { DeletePreset(name); });
        m_libraryGrid->addWidget(card, i / kColumns, i % kColumns);
    }
}

void MainWindow::SaveCurrentCrosshair() {
    QString base = QStringLiteral("Crosshair");
    if (m_config.source == mirino::kSourceCode) {
        const QString code = m_codeText.trimmed();
        if (code.startsWith(QStringLiteral("CS"), Qt::CaseInsensitive)) {
            base = QStringLiteral("CS2");
        } else if (code.startsWith(QStringLiteral("0;")) ||
                   code.contains(QStringLiteral(";P;"))) {
            base = QStringLiteral("VALORANT");
        }
    } else {
        const std::wstring path = mirino::GetImagePath(m_config);
        if (!path.empty()) {
            base = QFileInfo(QString::fromStdWString(path)).completeBaseName();
        }
    }
    QString suggestion = base + QStringLiteral(" 1");
    for (int n = 1; n < 1000; ++n) {
        const QString candidate = base + QStringLiteral(" %1").arg(n);
        if (FindPresetIndex(candidate) < 0) {
            suggestion = candidate;
            break;
        }
    }

    bool ok = false;
    const QString name = QInputDialog::getText(this, QStringLiteral("Save crosshair"),
                                               QStringLiteral("Crosshair name:"),
                                               QLineEdit::Normal, suggestion, &ok)
                             .trimmed();
    if (!ok || name.isEmpty()) {
        return;
    }

    const int existing = FindPresetIndex(name);
    if (existing >= 0) {
        if (QMessageBox::question(
                this, QStringLiteral("Save crosshair"),
                QStringLiteral("\"%1\" already exists. Replace it?")
                    .arg(m_presets[size_t(existing)].name),
                QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) {
            return;
        }
    }

    SavedPreset preset;
    preset.name = name;
    preset.code = m_codeText;
    preset.config = m_config;
    if (existing >= 0) {
        m_presets[size_t(existing)] = preset;
    } else {
        m_presets.push_back(preset);
    }
    SavePresets();
    RefreshLibrary();
    UpdateLibraryBadge();
    SetStatus(QStringLiteral("Crosshair \"%1\" saved to the Library.").arg(name), kInk);
}

void MainWindow::LoadPreset(const QString& name) {
    const int index = FindPresetIndex(name);
    if (index < 0) {
        return;
    }
    const SavedPreset& preset = m_presets[size_t(index)];
    mirino::CrosshairConfig loaded = preset.config;
    loaded.monitorIndex = m_config.monitorIndex;
    loaded.overlayMode = m_config.overlayMode;
    m_config = loaded;
    m_codeText = preset.code;
    m_imagePathLoaded.clear();
    if (m_config.source == mirino::kSourceImage) {
        EnsureImageLoaded();
    }
    ApplyConfigToControls();
    RefreshPreview();
    UpdateOverlay();
    SaveSettings();
    SelectPage(0);
    if (m_config.source == mirino::kSourceImage && m_imageCache.Empty()) {
        SetImportStatus(QStringLiteral("Crosshair \"%1\" loaded, but the image is missing.")
                            .arg(preset.name),
                        kInk);
        SetStatus(QStringLiteral("Crosshair image not found."), kError);
    } else {
        SetImportStatus(QStringLiteral("Crosshair \"%1\" loaded from the Library.").arg(preset.name),
                        kInk);
        SetStatus(QStringLiteral("Crosshair \"%1\" loaded.").arg(preset.name), kInk);
    }
}

void MainWindow::RenamePreset(const QString& name) {
    const int index = FindPresetIndex(name);
    if (index < 0) {
        return;
    }
    const QString currentName = m_presets[size_t(index)].name;
    bool ok = false;
    const QString newName = QInputDialog::getText(this, QStringLiteral("Rename crosshair"),
                                                  QStringLiteral("New name:"),
                                                  QLineEdit::Normal, currentName, &ok)
                                .trimmed();
    if (!ok || newName.isEmpty() || newName.compare(currentName, Qt::CaseInsensitive) == 0) {
        return;
    }
    const int other = FindPresetIndex(newName);
    if (other >= 0 && other != index) {
        QMessageBox::information(
            this, QStringLiteral("Rename crosshair"),
            QStringLiteral("A crosshair named \"%1\" already exists.")
                .arg(m_presets[size_t(other)].name));
        return;
    }
    m_presets[size_t(index)].name = newName;
    SavePresets();
    RefreshLibrary();
    SetStatus(QStringLiteral("\"%1\" renamed to \"%2\".").arg(currentName, newName), kInk);
}

void MainWindow::DeletePreset(const QString& name) {
    const int index = FindPresetIndex(name);
    if (index < 0) {
        return;
    }
    const QString stored = m_presets[size_t(index)].name;
    if (QMessageBox::question(this, QStringLiteral("Delete crosshair"),
                              QStringLiteral("Delete \"%1\" from the Library?").arg(stored),
                              QMessageBox::Yes | QMessageBox::No,
                              QMessageBox::No) != QMessageBox::Yes) {
        return;
    }
    m_presets.erase(m_presets.begin() + index);
    SavePresets();
    RefreshLibrary();
    UpdateLibraryBadge();
    SetStatus(QStringLiteral("Crosshair \"%1\" deleted.").arg(stored), kMuted);
}

// ---------------------------------------------------------------------------
// Immagini
// ---------------------------------------------------------------------------

void MainWindow::ImportImagePath(const QString& sourcePath) {
    if (sourcePath.isEmpty()) {
        return;
    }
    const QFileInfo info(sourcePath);
    const QString source = info.absoluteFilePath();
    if (mirino::LoadImageFile(source.toStdWString()).Empty()) {
        SetImportStatus(
            QStringLiteral("Image could not be read: choose a PNG, JPG, BMP, GIF or TIFF."),
            kError);
        SetStatus(QStringLiteral("Image import failed."), kError);
        return;
    }

    QString storedPath = source;
    const QString images = ImagesDirectory();
    if (!images.isEmpty() &&
        info.absolutePath().compare(QDir(images).absolutePath(), Qt::CaseInsensitive) != 0) {
        QFile file(source);
        if (file.open(QIODevice::ReadOnly)) {
            QCryptographicHash hash(QCryptographicHash::Md5);
            hash.addData(&file);
            file.close();
            const QString digest = QString::fromLatin1(hash.result().toHex().left(8));
            QString stem = info.completeBaseName();
            if (stem.size() > 48) {
                stem = stem.left(48);
            }
            const QString suffix = info.suffix().toLower();
            const QString destination = images + QStringLiteral("\\") + stem +
                                        QStringLiteral("-") + digest +
                                        (suffix.isEmpty() ? QString()
                                                          : QStringLiteral(".") + suffix);
            if (!QFileInfo::exists(destination)) {
                QFile::copy(source, destination);
            }
            if (QFileInfo::exists(destination)) {
                storedPath = destination;
            }
        }
    }

    mirino::SetImagePath(&m_config, QDir::toNativeSeparators(storedPath).toStdWString());
    m_config.source = mirino::kSourceImage;
    m_imagePathLoaded.clear();
    EnsureImageLoaded();
    ApplyConfigToControls();
    RefreshPreview();
    UpdateOverlay();
    SaveSettings();
    if (m_imageCache.Empty()) {
        SetImportStatus(
            QStringLiteral("Image could not be read: choose a PNG, JPG, BMP, GIF or TIFF."),
            kError);
    } else {
        SetImportStatus(QStringLiteral("Image loaded: %1").arg(info.fileName()), kInk);
        SetStatus(QStringLiteral("Image imported."), kInk);
    }
}

void MainWindow::BrowseImage() {
    const QString file = QFileDialog::getOpenFileName(
        this, QStringLiteral("Choose the crosshair image"), QString(),
        QStringLiteral("Images (*.png *.jpg *.jpeg *.bmp *.gif *.tif *.tiff)"));
    if (file.isEmpty()) {
        return;
    }
    ImportImagePath(file);
}
