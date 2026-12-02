// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <QWidget>
#include <QJsonObject>
class QComboBox;
class QLineEdit;
class QFormLayout;
class QLabel;
namespace Levoria {
class ThemeStudio : public QWidget {
public:
    explicit ThemeStudio(QWidget* parent = nullptr);
    bool prepareToClose();
protected:
    void showEvent(QShowEvent* event) override;
private:
    void refreshChoices();
    void loadSelection();
    void showDocument();
    QJsonObject document() const;
    QComboBox* m_themes;
    QLineEdit* m_name;
    QFormLayout* m_colors;
    QLabel* m_status;
    QJsonObject m_document;
    QString m_fileId;
    bool m_dirty = false;
};
}
