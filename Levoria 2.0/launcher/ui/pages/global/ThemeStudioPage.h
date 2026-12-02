#pragma once

#include "levoria/ThemeStudio.h"
#include "ui/pages/BasePage.h"

class ThemeStudioPage : public Levoria::ThemeStudio, public BasePage {
public:
    explicit ThemeStudioPage(QWidget* parent = nullptr) : Levoria::ThemeStudio(parent) {}
    QString displayName() const override { return tr("Themes"); }
    QIcon icon() const override { return QIcon::fromTheme("themes"); }
    QString id() const override { return "levoria-themes"; }
    bool apply() override { return prepareToClose(); }
};
