// SPDX-License-Identifier: GPL-3.0-only
#include "Application.h"
#include "InstanceList.h"
#include "ui/themes/ThemeManager.h"
#include "ui/InstanceWindow.h"
#include "ui/widgets/PageContainer.h"
#include "ui/pages/global/AccountListPage.h"
#include "ui/pages/global/APIPage.h"
#include "ui/dialogs/NewInstanceDialog.h"
#include "levoria/HorizonWidget.h"
#include "minecraft/auth/steps/MSADeviceCodeStep.h"
#include <QComboBox>
#include <QCheckBox>
#include "ui/widgets/AppearanceWidget.h"
#include <QDialogButtonBox>
#include <QWizard>
#include <QLineEdit>
#include <QToolButton>
#include <QDebug>
#include <QTest>
#include <QSignalSpy>
#include <QStackedWidget>
#include <QPlainTextEdit>
#include <QInputDialog>
#include <QPushButton>
#include <QFile>
#include <QFileInfo>
#include <QElapsedTimer>
#include <QLabel>
#include <QProcess>
#include <QSettings>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include "settings/SettingsObject.h"
#include "ui/instanceview/InstanceView.h"
#include <QDir>
#include <QTimer>
#include <QWidget>
#include <QToolBar>
#include <QAction>
#include <QMenu>

class DiscoverSmokeTask : public InstanceTask {
    void executeTask() override { emitSucceeded(); }
};

int main(int argc, char** argv)
{
    Application app(argc, argv);
    Q_INIT_RESOURCE(multimc);
    Q_INIT_RESOURCE(backgrounds);
    Q_INIT_RESOURCE(documents);
    Q_INIT_RESOURCE(levoria);
    Q_INIT_RESOURCE(horizon);
    Q_INIT_RESOURCE(pe_dark);
    Q_INIT_RESOURCE(pe_light);
    Q_INIT_RESOURCE(pe_blue);
    Q_INIT_RESOURCE(pe_colored);
    Q_INIT_RESOURCE(breeze_dark);
    Q_INIT_RESOURCE(breeze_light);
    Q_INIT_RESOURCE(OSX);
    Q_INIT_RESOURCE(iOS);
    Q_INIT_RESOURCE(flat);
    Q_INIT_RESOURCE(flat_white);
    Q_INIT_RESOURCE(shaders);
    if (qEnvironmentVariableIsSet("LEVORIA_HORIZON_EMBED_PREFLIGHT")) {
        const auto binary = qEnvironmentVariable("LEVORIA_HORIZON_TEST_EXECUTABLE");
        if (!QFileInfo(binary).isExecutable()) return 70;
        QSettings().setValue("HorizonOfficialLauncherPath", binary);
        Levoria::HorizonWidget horizon;
        horizon.resize(1200, 800);
        horizon.show();
        QElapsedTimer elapsed; elapsed.start();
        auto* surface = horizon.findChild<QWidget*>("horizonEmbedSurface");
        while (elapsed.elapsed() < 15000 && (!surface || !surface->property("horizonAttached").toBool())) {
            QApplication::processEvents(QEventLoop::AllEvents, 100);
            QTest::qWait(50);
        }
        if (!surface || !surface->property("horizonAttached").toBool()) return 71;
        qInfo() << "Official Horizon window embedded";
        QTest::qWait(15000);
        return 0;
    }
    if (qEnvironmentVariableIsSet("LEVORIA_AUTH_PREFLIGHT")) {
        AccountData account;
        MSADeviceCodeStep step(&account);
        QObject::connect(&step, &MSADeviceCodeStep::authorizeWithBrowser, &app, [&app, &step](const QString& url, const QString& code, int expires) {
            const QUrl verification(url);
            const bool valid = verification.scheme() == "https" && !verification.host().isEmpty() && !code.isEmpty() && expires > 0;
            step.abort();
            qInfo() << "Native Microsoft device-code preflight accepted:" << valid;
            app.exit(valid ? 0 : 40);
        });
        QObject::connect(&step, &AuthStep::finished, &app, [&app](AccountTaskState, const QString&) { app.exit(41); });
        QTimer::singleShot(0, &step, &MSADeviceCodeStep::perform);
        QTimer::singleShot(20000, &app, [&app, &step] { step.abort(); app.exit(42); });
        return app.exec();
    }
    // The isolated fixture has no accounts; skip only its startup login wizard.
    QTimer dismissSetup;
    QObject::connect(&dismissSetup, &QTimer::timeout, &app, [&dismissSetup] {
        for (auto* widget : QApplication::topLevelWidgets()) if (auto* wizard = qobject_cast<QWizard*>(widget)) {
            wizard->QDialog::done(QDialog::Accepted);
            dismissSetup.stop();
            break;
        }
    });
    dismissSetup.start(100);
    QTimer::singleShot(1500, &app, [&app] {
        bool found = false;
        for (auto* widget : QApplication::topLevelWidgets()) {
            if (widget->objectName() != "MainWindow") continue;
            if (widget->windowTitle() != "Levoria") { app.exit(59); return; }
            {
                const auto originalClientId = app.settings()->get("MSAClientIDOverride");
                app.settings()->set("MSAClientIDOverride", "");
                app.updateCapabilities();
                AccountListPage accounts;
                auto* addMicrosoft = accounts.findChild<QAction*>("actionAddMicrosoft");
                if (!addMicrosoft || !addMicrosoft->isEnabled()) { app.exit(22); return; }
                bool loginShown = false;
                const bool configured = !app.getMSAClientID().isEmpty();
                QTimer::singleShot(0, &app, [&loginShown, configured] {
                    for (auto* w : QApplication::topLevelWidgets()) if (w->objectName() == (configured ? "MSALoginDialog" : "microsoftSignInSetup")) {
                        loginShown = true; qobject_cast<QDialog*>(w)->reject();
                    }
                });
                addMicrosoft->trigger();
                if (!loginShown) { app.exit(23); return; }
                APIPage services;
                auto* clientId = services.findChild<QLineEdit*>("msaClientID");
                if (!clientId) { app.exit(24); return; }
                clientId->setText("00000000402b5328");
                if (!clientId->hasAcceptableInput()) { app.exit(25); return; }
                clientId->setText("12345678-1234-1234-ABCD-1234567890AB");
                if (!clientId->hasAcceptableInput()) { app.exit(25); return; }
                services.apply();
                if (app.getMSAClientID() != clientId->text()) { app.exit(26); return; }
                app.settings()->set("MSAClientIDOverride", originalClientId);
                app.updateCapabilities();
            }
            widget->resize(1120, 740);
            if (auto* view = widget->findChild<InstanceView*>(); view && view->model()->rowCount() > 0)
                view->setCurrentIndex(view->model()->index(0, 0));
            QApplication::processEvents();
            const auto directory = qEnvironmentVariable("LEVORIA_PREVIEW_DIR");
            if (!directory.isEmpty()) {
                QDir().mkpath(directory);
                if (!widget->grab().save(QDir(directory).filePath("main-window.png"))) { app.exit(2); return; }
            }
            auto* view = widget->findChild<InstanceView*>("libraryView");
            auto* search = widget->findChild<QLineEdit*>("librarySearch");
            if (!view || !search || widget->findChild<QToolButton*>("compactCardsButton") ||
                widget->findChild<QComboBox*>("libraryActionPosition")) { app.exit(3); return; }
            AppearanceWidget appearance(false);
            auto* compact = appearance.findChild<QCheckBox*>("libraryCompactCards");
            auto* position = appearance.findChild<QComboBox*>("libraryActionPosition");
            if (!compact || !position) { app.exit(45); return; }
            auto applyAppearance = [&] { appearance.applySettings(); app.globalSettingsApplied(); QApplication::processEvents(); };

            const int originalCount = view->model()->rowCount();
            if (!originalCount) { app.exit(4); return; }
            search->setText("no-such-instance-9f35");
            QApplication::processEvents();
            if (view->model()->rowCount() != 0) { app.exit(5); return; }
            auto* launch = widget->findChild<QAction*>("actionLaunchInstance");
            if (!launch || launch->isEnabled()) { app.exit(11); return; }
            search->clear();
            QApplication::processEvents();
            if (view->model()->rowCount() != originalCount) { app.exit(6); return; }
            compact->setChecked(true);
            applyAppearance();
            QApplication::processEvents();
            if (view->visualRect(view->model()->index(0, 0)).height() != 90) { app.exit(7); return; }
            if (!directory.isEmpty()) widget->grab().save(QDir(directory).filePath("library-compact.png"));
            compact->setChecked(false);
            applyAppearance();
            widget->resize(860, 580);
            QApplication::processEvents();
            for (int n = 0; n < view->model()->rowCount(); ++n) {
                auto index = view->model()->index(n, 0);
                if (view->indexAt(view->visualRect(index).center()) != index) { app.exit(8); return; }
            }
            if (!directory.isEmpty()) widget->grab().save(QDir(directory).filePath("library-small.png"));
            widget->resize(1180, 780);
            view->setCurrentIndex(view->model()->index(0, 0));
            QApplication::processEvents();
            if (!directory.isEmpty()) widget->grab().save(QDir(directory).filePath("main-window.png"));
            auto* sidebar = widget->findChild<QWidget*>("instanceActionSidebar");
            auto* bottomBar = widget->findChild<QWidget*>("selectionBar");
            if (!position || !sidebar || !bottomBar) { app.exit(45); return; }
            position->setCurrentIndex(0);
            applyAppearance();
            QApplication::processEvents();
            if (!sidebar->isVisible() || bottomBar->isVisible() || app.settings()->get("LibraryActionPosition") != "right" ||
                sidebar->mapTo(widget, QPoint()).x() < view->mapTo(widget, QPoint(view->width(), 0)).x()) { app.exit(46); return; }
            const QStringList sidebarOrder{"Launch", "Kill", "Edit", "Change Group", "Folder", "Export", "Copy", "Delete", "Create Shortcut"};
            const auto sidebarButtons = sidebar->findChildren<QToolButton*>();
            if (sidebarButtons.size() != sidebarOrder.size()) { app.exit(47); return; }
            for (int i = 0; i < sidebarOrder.size(); ++i) {
                auto* button = sidebarButtons[i];
                if (button->toolButtonStyle() != Qt::ToolButtonTextOnly || button->text() != sidebarOrder[i] || !button->defaultAction() ||
                    button->isEnabled() != button->defaultAction()->isEnabled()) {
                    qWarning() << "Sidebar action mismatch:" << i << button->text() << sidebarOrder[i]
                               << button->isEnabled() << (button->defaultAction() && button->defaultAction()->isEnabled())
                               << button->menu() << (button->defaultAction() ? button->defaultAction()->menu() : nullptr);
                    app.exit(48); return;
                }
                if (auto* menu = button->defaultAction()->menu()) {
                    auto opened = std::make_shared<bool>(false);
                    QTimer::singleShot(0, menu, [menu, opened] { *opened = menu->isVisible(); menu->close(); });
                    button->showMenu();
                    QApplication::processEvents();
                    if (!*opened) { app.exit(50); return; }
                }
            }
            if (!directory.isEmpty()) widget->grab().save(QDir(directory).filePath("library-right-actions.png"));
            widget->resize(860, 580); QApplication::processEvents();
            if (!directory.isEmpty()) widget->grab().save(QDir(directory).filePath("library-right-small.png"));
            position->setCurrentIndex(1);
            applyAppearance();
            widget->resize(1180, 780); QApplication::processEvents();
            if (sidebar->isVisible() || !bottomBar->isVisible() || app.settings()->get("LibraryActionPosition") != "bottom") { app.exit(49); return; }
            const auto bottomButtons = bottomBar->findChildren<QToolButton*>();
            if (bottomButtons.size() != sidebarButtons.size()) { app.exit(51); return; }
            for (int i = 0; i < bottomButtons.size(); ++i) {
                auto* button = bottomButtons[i];
                if (button->defaultAction() != sidebarButtons[i]->defaultAction() || button->text() != sidebarOrder[i] || !button->isVisible()) { app.exit(52); return; }
                if (auto* menu = button->defaultAction()->menu()) {
                    auto opened = std::make_shared<bool>(false);
                    QTimer::singleShot(0, menu, [menu, opened] { *opened = menu->isVisible(); menu->close(); });
                    button->showMenu(); QApplication::processEvents();
                    if (!*opened) { app.exit(53); return; }
                }
            }
            AppearanceWidget reloadedAppearance(false);
            if (reloadedAppearance.findChild<QComboBox*>("libraryActionPosition")->currentIndex() != 1 ||
                reloadedAppearance.findChild<QCheckBox*>("libraryCompactCards")->isChecked()) { app.exit(54); return; }
            if (!directory.isEmpty()) widget->grab().save(QDir(directory).filePath("library-bottom-actions.png"));
            widget->resize(860, 580); QApplication::processEvents();
            if (!directory.isEmpty()) widget->grab().save(QDir(directory).filePath("library-bottom-small.png"));
            for (auto* button : bottomButtons) if (!bottomBar->rect().contains(button->mapTo(bottomBar, button->rect().bottomRight()))) { app.exit(55); return; }
            widget->resize(1180, 780); QApplication::processEvents();
            appearance.resize(780, 760);
            if (!directory.isEmpty()) appearance.grab().save(QDir(directory).filePath("appearance-library.png"));

            QObject::disconnect(view, &InstanceView::playRequested, widget, nullptr);
            QSignalSpy plays(view, &InstanceView::playRequested);
            const auto firstCard = view->visualRect(view->model()->index(0, 0));
            QTest::mouseClick(view->viewport(), Qt::LeftButton, Qt::NoModifier, QPoint(firstCard.right() - 36, firstCard.top() + 168));
            if (plays.count() != 1) { app.exit(10); return; }
            auto* stack = widget->findChild<QStackedWidget*>("mainPageStack");
            auto* embedded = widget->findChild<QWidget*>("embeddedTools");
            if (!stack || !embedded || embedded->isWindow()) { app.exit(12); return; }
            auto visibleWindows = [] { int n = 0; for (auto* w : QApplication::topLevelWidgets()) if (w->isVisible()) ++n; return n; };
            const int windowsBefore = visibleWindows();
            for (const auto& page : {"Discover", "Screenshots", "Sync"}) {
                auto* button = widget->findChild<QToolButton*>(QString("nav") + page);
                if (!button) { app.exit(13); return; }
                button->click(); QApplication::processEvents();
                if (stack->currentIndex() == 0 || visibleWindows() != windowsBefore) { app.exit(14); return; }
                if (!directory.isEmpty()) widget->grab().save(QDir(directory).filePath(QString("page-%1.png").arg(page)));
            }
            auto* discoverButton = widget->findChild<QToolButton*>("navDiscover");
            discoverButton->click();
            auto* discover = widget->findChild<NewInstanceDialog*>("embeddedDiscover");
            if (!discover || discover->isWindow() || discover->isModal() || !discoverButton->isChecked()) { app.exit(27); return; }
            auto* discoverPages = discover->findChild<PageContainer*>();
            if (!discoverPages || discoverPages->selectedPage()->id() != "modrinth") { app.exit(28); return; }
            auto* searchTerm = dynamic_cast<QWidget*>(discoverPages->selectedPage())->findChild<QLineEdit*>("searchEdit");
            auto* instanceName = discover->findChild<QLineEdit*>("instNameTextBox");
            if (!searchTerm || !instanceName) { app.exit(29); return; }
            searchTerm->setText("Preserved discover search");
            instanceName->setText("Preserved instance name");
            widget->findChild<QToolButton*>("navLibrary")->click(); discoverButton->click();
            if (widget->findChild<NewInstanceDialog*>("embeddedDiscover") != discover || searchTerm->text() != "Preserved discover search" ||
                instanceName->text() != "Preserved instance name" || visibleWindows() != windowsBefore) { app.exit(30); return; }
            // Exercise creation handoff without downloading a pack or creating a real instance.
            QObject::disconnect(discover, &NewInstanceDialog::instanceRequested, widget, nullptr);
            QSignalSpy requested(discover, &NewInstanceDialog::instanceRequested);
            discover->setSuggestedPack("Test pack", new DiscoverSmokeTask);
            auto* createInstance = discover->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok);
            if (!createInstance || !createInstance->isEnabled() || createInstance->autoDefault()) { app.exit(31); return; }
            createInstance->click();
            std::unique_ptr<InstanceTask> requestedTask(discover->extractTask());
            if (requested.count() != 1 || !requestedTask || requestedTask->name() != "Preserved instance name" ||
                requestedTask->targetDir() != discover->instDir() || createInstance->isEnabled() || !discover->isVisible() ||
                discover->extractTask() != nullptr) { app.exit(32); return; }
            discover->reject();
            if (stack->currentIndex() != 0 || !widget->findChild<QToolButton*>("navLibrary")->isChecked()) { app.exit(33); return; }
            widget->findChild<QToolButton*>("navSync")->click(); QApplication::processEvents();
            if (!directory.isEmpty()) widget->grab().save(QDir(directory).filePath("sync-v1-layout.png"));
            auto* friends = widget->findChild<QToolButton*>("navFriends");
            if (!friends || widget->findChild<QToolButton*>("navShared") || widget->findChild<QToolButton*>("navFiles") || widget->findChild<QToolButton*>("navCaptures")) { app.exit(55); return; }
            friends->click(); QApplication::processEvents();
            if (stack->currentWidget()->objectName() != "modrinthPage") { app.exit(56); return; }
            if (!directory.isEmpty()) widget->grab().save(QDir(directory).filePath("navFriends.png"));
            auto* horizonButton = widget->findChild<QToolButton*>("navHorizon");
            if (!horizonButton) { app.exit(57); return; }
            horizonButton->click(); QApplication::processEvents();
            if (stack->currentWidget()->objectName() != "horizonPage") { app.exit(58); return; }
            if (!directory.isEmpty()) widget->grab().save(QDir(directory).filePath("navHorizon.png"));
            widget->findChild<QToolButton*>("navLibrary")->click();
            for (const auto& name : {"mainToolBar", "instanceToolBar", "newsToolBar"}) {
                auto* bar = widget->findChild<QToolBar*>(name); bar->show(); QApplication::processEvents();
                if (bar->isVisible() || bar->isWindow()) { app.exit(16); return; }
                bar->hide();
            }
            app.globalSettingsApplied(); QApplication::processEvents();
            auto* createGroup = widget->findChild<QPushButton*>("createGroupButton");
            if (!createGroup) { app.exit(17); return; }
            const QString testGroup = "Smoke test group";
            if (app.instances()->getGroups().contains(testGroup)) app.instances()->deleteGroup(testGroup);
            QTimer::singleShot(0, &app, [testGroup] {
                for (auto* window : QApplication::topLevelWidgets()) if (auto* input = qobject_cast<QInputDialog*>(window)) {
                    input->setTextValue(testGroup); input->accept();
                }
            });
            createGroup->click(); QApplication::processEvents();
            if (!app.instances()->getGroups().contains(testGroup) || app.instances()->createGroup(testGroup)) { app.exit(18); return; }
            discoverButton->click();
            if (discover->findChild<QComboBox*>("groupBox")->findText(testGroup) < 0) { app.exit(34); return; }
            widget->findChild<QToolButton*>("navLibrary")->click();
            const auto instanceId = app.instances()->at(0)->id();
            const auto oldGroup = app.instances()->getInstanceGroup(instanceId);
            app.instances()->setInstanceGroup(instanceId, testGroup);
            app.instances()->setInstanceGroup(instanceId, oldGroup);
            QFile groupFile(QDir::current().filePath("instgroups.json"));
            if (!groupFile.open(QIODevice::ReadOnly)) { app.exit(19); return; }
            auto groups = QJsonDocument::fromJson(groupFile.readAll()).object().value("groups").toObject(); groupFile.close();
            if (!groups.contains(testGroup) || !groups.value(testGroup).toObject().value("instances").toArray().isEmpty()) { app.exit(20); return; }
            if (!directory.isEmpty()) widget->grab().save(QDir(directory).filePath("library-groups.png"));
            app.instances()->renameGroup(testGroup, "Smoke renamed group");
            if (!app.instances()->getGroups().contains("Smoke renamed group")) { app.exit(21); return; }
            app.instances()->deleteGroup("Smoke renamed group");
            QApplication::processEvents();
            if (!directory.isEmpty()) widget->grab().save(QDir(directory).filePath("main-window.png"));
            auto* instanceWindow = app.showInstanceWindow(app.instances()->at(0), "settings");
            instanceWindow->resize(1100, 780);
            QApplication::processEvents();
            auto* pages = instanceWindow->findChild<PageContainer*>();
            if (!pages || !pages->selectedPage() || pages->selectedPage()->id() != "settings") { app.exit(9); return; }
            if (!directory.isEmpty()) instanceWindow->grab().save(QDir(directory).filePath("instance-settings.png"));
            instanceWindow->selectPage("version");
            QApplication::processEvents();
            if (!directory.isEmpty()) instanceWindow->grab().save(QDir(directory).filePath("instance-version.png"));
            for (const auto& theme : {"levoria-light", "levoria-oled", "levoria-rose-gold", "levoria-sapphire"}) {
                app.themeManager()->setApplicationTheme(theme);
                QApplication::processEvents();
                if (!directory.isEmpty()) widget->grab().save(QDir(directory).filePath(QString("library-%1.png").arg(theme)));
            }
            app.themeManager()->setApplicationTheme("levoria-amethyst");
            qInfo() << "Microsoft setup/cancel and client ID entry, library search, embedded pages, preserved drafts, hidden toolbars, persistent groups, card layouts, hit testing and instance settings passed";
            found = true;
        }
        app.exit(found ? 0 : 1);
    });
    return app.exec();
}
