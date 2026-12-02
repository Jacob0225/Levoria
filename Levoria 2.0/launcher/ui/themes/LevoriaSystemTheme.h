// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "LevoriaTheme.h"
#include <QGuiApplication>
#include <QStyleHints>
class LevoriaSystemTheme : public LevoriaTheme {
public:
    QString id() override { return "levoria-system"; }
    QString name() override { return QObject::tr("Levoria System"); }
    QPalette colorScheme() override { return resolved().colorScheme(); }
    QString appStyleSheet() override { return resolved().appStyleSheet(); }
    QColor fadeColor() override { return resolved().fadeColor(); }
private:
    LevoriaTheme resolved() const {
        return LevoriaTheme(QGuiApplication::styleHints()->colorScheme() == Qt::ColorScheme::Light ? "light" : "");
    }
};
