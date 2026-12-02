// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "DarkTheme.h"
#include "LevoriaPalettes.h"
#include <QRegularExpression>

class LevoriaTheme : public DarkTheme {
public:
    explicit LevoriaTheme(QString suffix = {}, QString label = QObject::tr("Dark"), QString accent = "#42e686", QMap<QString, QString> overrides = {})
        : m_id(suffix.isEmpty() ? QStringLiteral("levoria") : "levoria-" + suffix), m_label(std::move(label)), m_accent(std::move(accent))
    {
        const QString paletteId = suffix == "crimson" ? "cherry-cola" : suffix == "graphite" ? "slate" : suffix == "obsidian" ? "obsidian-gold" : suffix;
        m_colors = levoriaPalettes.value(paletteId);
        m_colors.insert(overrides);
        m_accent = m_colors.value("#42e686", m_accent);
    }
    QString id() override { return m_id; }
    QString name() override { return "Levoria " + m_label; }
    QColor fadeColor() override { return color("#0b0d10"); }
    QPalette colorScheme() override
    {
        auto p = DarkTheme::colorScheme();
        p.setColor(QPalette::Window, color("#101317"));
        p.setColor(QPalette::Base, color("#0b0d10"));
        p.setColor(QPalette::AlternateBase, color("#151a1f"));
        p.setColor(QPalette::Button, color("#1b2128"));
        p.setColor(QPalette::Mid, color("#242c35"));
        p.setColor(QPalette::WindowText, color("#f3f7fa"));
        p.setColor(QPalette::Text, color("#f3f7fa"));
        p.setColor(QPalette::ButtonText, color("#f3f7fa"));
        p.setColor(QPalette::Highlight, QColor(m_accent));
        p.setColor(QPalette::HighlightedText, primaryText());
        p.setColor(QPalette::Link, QColor(m_accent));
        p.setColor(QPalette::PlaceholderText, color("#96a1ad"));
        p.setColor(QPalette::Disabled, QPalette::Text, color("#616472"));
        p.setColor(QPalette::Disabled, QPalette::ButtonText, color("#616472"));
        return p;
    }
    QString appStyleSheet() override
    {
        QString sheet = QString::fromUtf8(R"(
            QWidget { font-size: 10pt; }
            QWidget#libraryContent { background: #0b0d10; }
            QFrame#navigationRail { background: #101317; border-right: 1px solid #242c35; }
            QToolButton[navigationButton="true"] { border: 0; border-radius: 12px; padding: 3px; font-size: 8pt; }
            QToolButton[navigationButton="true"]:checked { background: #214a35; color: #42e686; }
            QLabel#libraryTitle { font-size: 26pt; font-weight: 700; }
            QLabel#instanceHeading { font-size: 20pt; font-weight: 700; }
            QLabel#breadcrumb { color: #96a1ad; }
            QLabel#settingsPageTitle { font-size: 19pt; font-weight: 700; }
            QFrame#instanceActionSidebar { background: #151a1f; border: 1px solid #242c35; border-radius: 12px; }
            QFrame#instanceActionSidebar QToolButton { text-align: left; padding: 5px 7px; }
            QLabel#selectedInstanceTitle { font-weight: 600; }
            QToolButton#primaryButton, QPushButton#primaryButton { background: #42e686; color: PRIMARYTEXT; border: 0; font-weight: 600; padding: 10px 16px; }
            QToolButton#primaryButton:hover, QPushButton#primaryButton:hover { background: #42e686; border: 1px solid #f3f7fa; }
            QToolButton#primaryButton:disabled, QPushButton#primaryButton:disabled { background: #242c35; color: #616472; }
            QListView#settingsNavigation { background: #101317; border: 0; padding: 6px; border-radius: 12px; }
            QListView#settingsNavigation::item { border-radius: 8px; padding: 3px 8px; }
            QListView#settingsNavigation::item:selected { background: #214a35; color: #42e686; }
            QListView#settingsNavigation::item:hover { background: #242c35; }
            QGroupBox { background: #151a1f; border: 1px solid #242c35; border-radius: 12px; margin-top: 18px; padding: 16px 12px 12px; }
            QGroupBox::title { subcontrol-origin: margin; subcontrol-position: top left; padding: 0 8px; left: 12px; font-weight: 600; }
            QHeaderView::section { background: #1b2128; color: #96a1ad; border: 0; padding: 9px; }
            QTreeView, QTableView, QPlainTextEdit, QTextEdit { border: 1px solid #242c35; border-radius: 8px; }
            QScrollBar:vertical { width: 10px; background: transparent; margin: 0; }
            QScrollBar::handle:vertical { background: #242c35; min-height: 30px; border-radius: 5px; }
            QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }
            QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: transparent; }
            QToolBar { background: #101317; border: 0; spacing: 5px; padding: 6px; }
            QToolButton, QPushButton { border: 1px solid #242c35; border-radius: 7px; padding: 6px 10px; }
            QToolButton:hover, QPushButton:hover { background: #242c35; border-color: #42e686; }
            QToolButton:checked, QPushButton:default { background: #214a35; border-color: #42e686; }
            QLineEdit, QSpinBox, QDoubleSpinBox, QComboBox { border: 1px solid #242c35; border-radius: 6px; padding: 5px; }
            QLineEdit:focus, QPlainTextEdit:focus { border: 1px solid #42e686; }
            QGroupBox::indicator, QCheckBox::indicator, QAbstractItemView::indicator { width: 14px; height: 14px; border: 1px solid #96a1ad; border-radius: 3px; background: #151a1f; }
            QGroupBox::indicator:checked, QCheckBox::indicator:checked, QAbstractItemView::indicator:checked { background: #42e686; border-color: #42e686; }
            QGroupBox::indicator:disabled, QCheckBox::indicator:disabled, QAbstractItemView::indicator:disabled { border-color: #242c35; background: #101317; }
            QTabWidget::pane { border: 1px solid #242c35; }
            QTabBar::tab { padding: 9px 14px; background: #151a1f; }
            QTabBar::tab:selected { border-bottom: 2px solid #42e686; }
            QToolTip { color: #f3f7fa; background: #1b2128; border: 1px solid #42e686; padding: 5px; }
            QStatusBar { background: #101317; color: #96a1ad; }
         )");
        auto matches = QRegularExpression("#[0-9a-f]{6}").globalMatch(sheet);
        QList<QRegularExpressionMatch> tokens;
        while (matches.hasNext()) tokens.append(matches.next());
        for (auto it = tokens.crbegin(); it != tokens.crend(); ++it) {
            const QString token = it->captured();
            QColor replacement = token == "#42e686" ? QColor(m_accent) : color(token);
            if (token == "#214a35" && !m_colors.contains(token)) {
                const auto base = color("#101317");
                const QColor accent(m_accent);
                replacement = QColor::fromRgbF(base.redF() * .82 + accent.redF() * .18,
                                              base.greenF() * .82 + accent.greenF() * .18,
                                              base.blueF() * .82 + accent.blueF() * .18);
            }
            sheet.replace(it->capturedStart(), it->capturedLength(), replacement.name());
        }
        return sheet.replace("PRIMARYTEXT", primaryText().name());
    }
private:
    QColor color(const QString& token) const { return QColor(m_colors.value(token, token)); }
    QColor primaryText() const {
        const QColor accent(m_accent);
        return QColor(accent.redF() * .2126 + accent.greenF() * .7152 + accent.blueF() * .0722 > .55 ? "#07100d" : "#ffffff");
    }
    QMap<QString, QString> m_colors;
    QString m_id, m_label, m_accent;
};
