// SPDX-License-Identifier: GPL-3.0-only
#include "ThemeStudio.h"
#include "ThemeCatalog.h"
#include "V1ThemeDefaults.h"
#include "Application.h"
#include "settings/SettingsObject.h"
#include "ui/themes/ThemeManager.h"
#include <QColorDialog>
#include <QComboBox>
#include <QDateTime>
#include <QFileDialog>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QVBoxLayout>
#include <QUuid>

namespace Levoria {
ThemeStudio::ThemeStudio(QWidget* parent) : QWidget(parent)
{
    setObjectName("themeStudio");
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(24, 20, 24, 16);
    auto* title = new QLabel(tr("Themes")); title->setObjectName("libraryTitle"); layout->addWidget(title);
    auto* intro = new QLabel(tr("Choose a Levoria theme, import a V1 theme, or make your own color palette."));
    intro->setWordWrap(true); layout->addWidget(intro);
    m_themes = new QComboBox; m_themes->setObjectName("themeChoice"); layout->addWidget(m_themes);
    auto* icons = new QComboBox;
    for (auto* theme : APPLICATION->themeManager()->getValidIconThemes()) icons->addItem(theme->name(), theme->id());
    icons->setCurrentIndex(icons->findData(APPLICATION->settings()->get("IconTheme")));
    auto* iconForm = new QFormLayout; iconForm->addRow(tr("Icons"), icons); layout->addLayout(iconForm);
    connect(icons, &QComboBox::activated, this, [icons] {
        APPLICATION->settings()->set("IconTheme", icons->currentData());
        APPLICATION->themeManager()->applyCurrentlySelectedTheme();
    });
    auto* scroll = new QScrollArea; scroll->setWidgetResizable(true); scroll->setFrameShape(QFrame::NoFrame);
    auto* editor = new QWidget; m_colors = new QFormLayout(editor); m_colors->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    scroll->setWidget(editor); layout->addWidget(scroll, 1);
    m_name = new QLineEdit; m_name->setMaxLength(100); m_name->setObjectName("customThemeName");
    auto* nameForm = new QFormLayout; nameForm->addRow(tr("Custom theme name"), m_name); layout->addLayout(nameForm);
    connect(m_name, &QLineEdit::textEdited, this, [this] { m_dirty = true; });
    auto* actions = new QHBoxLayout;
    auto* importButton = new QPushButton(tr("Import V1 theme…"));
    auto* exportButton = new QPushButton(tr("Export theme…"));
    auto* apply = new QPushButton(tr("Save and apply custom theme"));
    actions->addWidget(importButton); actions->addWidget(exportButton); actions->addStretch(); actions->addWidget(apply);
    layout->addLayout(actions);
    m_status = new QLabel; m_status->setWordWrap(true); layout->addWidget(m_status);
    refreshChoices(); loadSelection();
    connect(m_themes, &QComboBox::activated, this, [this] {
        if (!prepareToClose()) { refreshChoices(); return; }
        APPLICATION->settings()->set("ApplicationTheme", m_themes->currentData());
        APPLICATION->themeManager()->applyCurrentlySelectedTheme();
        loadSelection();
    });
    connect(importButton, &QPushButton::clicked, this, [this] {
        if (!prepareToClose()) return;
        const auto path = QFileDialog::getOpenFileName(this, tr("Import Levoria V1 theme"), {}, tr("Levoria themes (*.json)"));
        if (path.isEmpty()) return;
        QString error; const auto imported = readTheme(path, &error);
        if (imported.isEmpty()) { m_status->setText(error); return; }
        m_document = imported; m_fileId.clear(); showDocument(); m_dirty = true;
        m_status->setText(tr("Imported. Save and apply to add this theme to your collection."));
    });
    connect(exportButton, &QPushButton::clicked, this, [this] {
        const auto path = QFileDialog::getSaveFileName(this, tr("Export theme"), "levoria.revoria-theme.json", tr("Levoria themes (*.json)"));
        if (path.isEmpty()) return;
        QString error;
        m_status->setText(writeTheme(path, document(), &error) ? tr("Theme exported.") : error);
    });
    connect(apply, &QPushButton::clicked, this, [this] {
        auto value = document(); QString error;
        if (!validTheme(value, &error)) { m_status->setText(error); return; }
        if (m_fileId.isEmpty()) m_fileId = QUuid::createUuid().toString(QUuid::Id128);
        value.insert("id", m_fileId); value.insert("updatedAt", QDateTime::currentDateTimeUtc().toString(Qt::ISODate));
        if (!QDir().mkpath(themeDirectory()) || !writeTheme(QDir(themeDirectory()).filePath(m_fileId + ".json"), value, &error)) {
            m_status->setText(error.isEmpty() ? tr("Could not create the theme folder.") : error); return;
        }
        m_document = value; m_dirty = false;
        APPLICATION->settings()->set("ApplicationTheme", "levoria-custom-" + m_fileId);
        APPLICATION->themeManager()->refresh();
        APPLICATION->themeManager()->applyCurrentlySelectedTheme();
        refreshChoices();
        m_status->setText(tr("Theme saved and applied."));
    });
}
void ThemeStudio::refreshChoices()
{
    QSignalBlocker blocker(m_themes); m_themes->clear();
    for (auto* theme : APPLICATION->themeManager()->getValidApplicationThemes())
        if (theme->id().startsWith("levoria")) m_themes->addItem(theme->name(), theme->id());
    m_themes->setCurrentIndex(m_themes->findData(APPLICATION->settings()->get("ApplicationTheme")));
}
void ThemeStudio::loadSelection()
{
    const auto id = m_themes->currentData().toString();
    m_fileId.clear();
    if (id.startsWith("levoria-custom-")) {
        m_fileId = id.mid(QString("levoria-custom-").size());
        m_document = readTheme(QDir(themeDirectory()).filePath(m_fileId + ".json"));
    } else {
        auto palette = defaultV1Palette();
        for (auto* theme : APPLICATION->themeManager()->getValidApplicationThemes()) if (theme->id() == id) {
            const auto colors = theme->colorScheme();
            palette.insert("surface1", colors.color(QPalette::Base).name());
            palette.insert("surface2", colors.color(QPalette::Window).name());
            palette.insert("surface3", colors.color(QPalette::AlternateBase).name());
            palette.insert("surface4", colors.color(QPalette::Button).name());
            palette.insert("surface5", colors.color(QPalette::Mid).name());
            palette.insert("textPrimary", colors.color(QPalette::Text).name());
            palette.insert("textSecondary", colors.color(QPalette::PlaceholderText).name());
            palette.insert("brand", colors.color(QPalette::Highlight).name());
            palette.insert("buttonSelected", colors.color(QPalette::Highlight).name());
        }
        m_document = {{"type", "revoria-theme"}, {"schemaVersion", 4}, {"name", m_themes->currentText() + tr(" Custom")},
                      {"baseTheme", id == "levoria" ? "dark" : id.mid(8)}, {"palette", palette},
                      {"createdAt", QDateTime::currentDateTimeUtc().toString(Qt::ISODate)}};
    }
    showDocument(); m_dirty = false;
}
void ThemeStudio::showDocument()
{
    while (m_colors->rowCount()) m_colors->removeRow(0);
    m_name->setText(m_document.value("name").toString());
    const auto palette = m_document.value("palette").toObject();
    const QMap<QString, QString> labels{{"surface1", tr("Background")}, {"surface2", tr("Sidebar")},
        {"surface3", tr("Cards")}, {"surface4", tr("Controls")}, {"surface5", tr("Borders")},
        {"textPrimary", tr("Text")}, {"textSecondary", tr("Secondary text")}, {"brand", tr("Accent")},
        {"buttonSelected", tr("Selected background")}, {"buttonSelectedOpacity", tr("Selection opacity")}};
    for (auto it = palette.begin(); it != palette.end(); ++it) {
        if (!labels.contains(it.key())) continue;
        if (it->isString() && QColor(it->toString()).isValid()) {
            auto* row = new QWidget; auto* horizontal = new QHBoxLayout(row); horizontal->setContentsMargins(0, 0, 0, 0);
            auto* value = new QLineEdit(it->toString()); value->setProperty("themeColorKey", it.key());
            auto* choose = new QPushButton(tr("Choose…"));
            horizontal->addWidget(value); horizontal->addWidget(choose); m_colors->addRow(labels.value(it.key()), row);
            connect(value, &QLineEdit::textChanged, this, [this] { m_dirty = true; });
            connect(choose, &QPushButton::clicked, this, [this, value] {
                const auto color = QColorDialog::getColor(QColor(value->text()), this);
                if (color.isValid()) value->setText(color.name());
            });
        } else if (it->isDouble()) {
            auto* value = new QSpinBox; value->setRange(0, 100); value->setValue(it->toInt()); value->setProperty("themeNumberKey", it.key());
            m_colors->addRow(labels.value(it.key()), value); connect(value, &QSpinBox::valueChanged, this, [this] { m_dirty = true; });
        }
    }
}
QJsonObject ThemeStudio::document() const
{
    auto value = m_document; auto palette = value.value("palette").toObject();
    for (auto* field : findChildren<QLineEdit*>()) if (field->property("themeColorKey").isValid()) palette.insert(field->property("themeColorKey").toString(), field->text());
    for (auto* field : findChildren<QSpinBox*>()) if (field->property("themeNumberKey").isValid()) palette.insert(field->property("themeNumberKey").toString(), field->value());
    value.insert("name", m_name->text().trimmed()); value.insert("palette", palette); return value;
}
void ThemeStudio::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    if (!m_dirty) { refreshChoices(); loadSelection(); }
}
bool ThemeStudio::prepareToClose()
{
    return !m_dirty || QMessageBox::question(this, tr("Unsaved theme"), tr("Discard the unsaved theme changes?")) == QMessageBox::Yes;
}
}
