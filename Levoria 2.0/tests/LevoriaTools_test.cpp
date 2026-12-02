// SPDX-License-Identifier: GPL-3.0-only
#include <QtTest>
#include <QComboBox>
#include <QCheckBox>
#include <QLineEdit>
#include <QLabel>
#include <QMessageBox>
#include <QFile>
#include <QImage>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QStackedWidget>
#include <QTableWidget>
#include <QTreeWidget>
#include <QTemporaryDir>
#include "levoria/ToolsWidget.h"
#include "ui/themes/LevoriaTheme.h"

class LevoriaToolsTest : public QObject {
    Q_OBJECT
private slots:
    void viewingSyncWithoutEditingDoesNotPrompt()
    {
        QTemporaryDir temporary;
        const auto oldDirectory = QDir::currentPath();
        struct Restore { QString path; ~Restore() { QDir::setCurrent(path); } } restore{oldDirectory};
        QVERIFY(QDir::setCurrent(temporary.path()));
        QString error;
        QVERIFY(Levoria::InstanceSync(Levoria::syncStorage()).configure({{"enabled", false}, {"keys", QJsonArray{"mouseSensitivity"}},
            {"paths", QJsonArray{"servers.dat"}}}, &error));
        Levoria::ToolInstance instance;
        instance.id = "test"; instance.name = "Test"; instance.root = temporary.filePath("game");
        QVERIFY(Levoria::InstanceSync::writeFile(instance.root, "options.txt", "version:3953\nmouseSensitivity:0.5\n", &error));
        Levoria::ToolsWidget widget([instance] { return QList<Levoria::ToolInstance>{instance}; }, "test");
        widget.show();
        bool prompted = false;
        QTimer dismiss;
        connect(&dismiss, &QTimer::timeout, &widget, [&prompted] {
            for (auto* w : QApplication::topLevelWidgets()) if (auto* box = qobject_cast<QMessageBox*>(w)) {
                prompted = true; box->done(QMessageBox::Yes);
            }
        });
        dismiss.start(10);
        for (int n = 0; n < 3; ++n) {
            widget.selectPage(1); QCoreApplication::processEvents();
            widget.selectPage(0); widget.selectPage(1);
            QVERIFY(!widget.property("syncPreferencesDirty").toBool());
            QVERIFY(widget.prepareToClose());
            QVERIFY(!prompted);
        }
    }
    void syncRowsPersist()
    {
        QTemporaryDir temporary;
        const auto oldDirectory = QDir::currentPath();
        struct Restore { QString path; ~Restore() { QDir::setCurrent(path); } } restore{oldDirectory};
        QVERIFY(QDir::setCurrent(temporary.path()));
        Levoria::ToolInstance instance; instance.id = "test"; instance.name = "Test"; instance.root = temporary.filePath("game");
        Levoria::ToolsWidget widget([instance] { return QList<Levoria::ToolInstance>{instance}; }, "test");
        widget.show(); widget.selectPage(1);
        auto* packs = widget.findChild<QCheckBox*>("syncToggleSyncresourcepacks");
        auto* servers = widget.findChild<QCheckBox*>("syncToggleSyncmultiplayerservers");
        QVERIFY(packs && servers);
        auto* saveButton = widget.findChild<QPushButton*>("primaryButton");
        QVERIFY(saveButton && saveButton->text() == "Save");
        QVERIFY(!widget.property("syncPreferencesDirty").toBool());
        QVERIFY(!packs->isChecked());
        QTest::mouseClick(packs, Qt::LeftButton, Qt::NoModifier, QPoint(packs->width() - 2, packs->height() / 2));
        QVERIFY(packs->isChecked());
        QTest::mouseClick(packs, Qt::LeftButton, Qt::NoModifier, QPoint(1, packs->height() / 2));
        QVERIFY(!packs->isChecked());
        packs->setChecked(true); servers->setChecked(true);
        QTRY_VERIFY(packs->property("knobPosition").toReal() > 0.99);
        packs->setChecked(false); QTRY_VERIFY(packs->property("knobPosition").toReal() < 0.01);
        packs->setChecked(true); QTRY_VERIFY(packs->property("knobPosition").toReal() > 0.99);
        widget.findChild<QListWidget*>("syncInstances")->item(0)->setCheckState(Qt::Checked);
        for (auto* b : widget.findChildren<QPushButton*>()) if (b->text() == "Save") b->click();
        QVERIFY(!widget.property("syncPreferencesDirty").toBool());
        auto config = Levoria::InstanceSync(Levoria::syncStorage()).configuration();
        QVERIFY(config.value("paths").toArray().contains("resourcepacks"));
        QVERIFY(config.value("paths").toArray().contains("servers.dat"));
        Levoria::ToolsWidget reopened([instance] { return QList<Levoria::ToolInstance>{instance}; }, "test");
        QVERIFY(!reopened.property("syncPreferencesDirty").toBool());
        QVERIFY(reopened.findChild<QCheckBox*>("syncToggleSyncresourcepacks")->isChecked());
    }
    void syncSaveClearsOnlyRealChanges()
    {
        QTemporaryDir temporary;
        QVERIFY(temporary.isValid());
        const auto oldDirectory = QDir::currentPath();
        struct Restore { QString path; ~Restore() { QDir::setCurrent(path); } } restore{oldDirectory};
        QVERIFY(QDir::setCurrent(temporary.path()));
        Levoria::ToolInstance instance; instance.id = "test"; instance.name = "Test"; instance.root = temporary.filePath("game");
        QDir().mkpath(instance.root);
        Levoria::ToolsWidget widget([&instance] { return QList<Levoria::ToolInstance>{instance}; }, "test");
        widget.show(); widget.selectPage(1);
        auto* page = widget.findChild<QStackedWidget*>()->widget(1);
        auto* keys = page->findChild<QLineEdit*>("levoriaSyncKeys");
        auto* members = page->findChild<QListWidget*>("syncInstances");
        auto* servers = page->findChild<QCheckBox*>("syncToggleSyncmultiplayerservers");
        QPushButton* save = nullptr;
        for (auto* b : page->findChildren<QPushButton*>()) if (b->text() == "Save") save = b;
        QVERIFY(keys && members && servers && save);
        keys->setText("mouseSensitivity"); servers->setChecked(true); members->item(0)->setCheckState(Qt::Checked);
        QVERIFY(widget.property("syncPreferencesDirty").toBool());
        save->click();
        QVERIFY(!widget.property("syncPreferencesDirty").toBool());
        QCOMPARE(Levoria::InstanceSync(Levoria::syncStorage()).configuration().value("paths").toArray(), QJsonArray{"servers.dat"});
        servers->setChecked(false);
        QVERIFY(widget.property("syncPreferencesDirty").toBool());
        servers->setChecked(true);
        QVERIFY(!widget.property("syncPreferencesDirty").toBool());
        widget.selectPage(0); widget.selectPage(1);
        instance.name = "Renamed test"; widget.refreshInstances();
        QVERIFY(!widget.property("syncPreferencesDirty").toBool());
        QVERIFY(widget.prepareToClose());
        Levoria::ToolsWidget reopened([instance] { return QList<Levoria::ToolInstance>{instance}; }, "test");
        auto* reloaded = reopened.findChild<QStackedWidget*>()->widget(1);
        QVERIFY(reloaded->findChild<QCheckBox*>("syncToggleSyncmultiplayerservers")->isChecked());
        QVERIFY(reopened.prepareToClose());
    }
    void editsGameOptionsAndFindsScreenshots()
    {
        QTemporaryDir temporary;
        QVERIFY(temporary.isValid());
        const auto oldDirectory = QDir::currentPath();
        struct Restore { QString path; ~Restore() { QDir::setCurrent(path); } } restore{oldDirectory};
        QVERIFY(QDir::setCurrent(temporary.path()));
        QString error;
        auto root = temporary.filePath("instances/test/.minecraft");
        QVERIFY(Levoria::InstanceSync::writeFile(root, "options.txt", "version:3953\nmusic:0.5\nkey_jump:key.keyboard.space\n", &error));
        QDir().mkpath(root + "/screenshots");
        QImage screenshot(640, 360, QImage::Format_RGB32); screenshot.fill(QColor("#42e686"));
        QVERIFY(screenshot.save(root + "/screenshots/test.png"));
        Levoria::ToolInstance instance; instance.id = "test"; instance.name = "Test instance"; instance.root = root;
        LevoriaTheme theme;
        qApp->setStyle("Fusion"); qApp->setPalette(theme.colorScheme()); qApp->setStyleSheet(theme.appStyleSheet());
        Levoria::ToolsWidget dialog([instance] { return QList<Levoria::ToolInstance>{instance}; }, "test");
        dialog.show();
        auto* tabs = dialog.findChild<QStackedWidget*>();
        QVERIFY(tabs); QCOMPARE(tabs->count(), 3);
        tabs->setCurrentIndex(0);
        auto* images = tabs->widget(0)->findChild<QListWidget*>("screenshotGallery");
        QVERIFY(images); QTRY_COMPARE(images->count(), 1);
        images->setCurrentRow(0);
        tabs->setCurrentIndex(2);
        auto* table = tabs->widget(2)->findChild<QTableWidget*>();
        QVERIFY(table); QCOMPARE(table->rowCount(), 3);
        for (int row = 0; row < table->rowCount(); ++row)
            if (table->item(row, 0)->text() == "music") table->item(row, 1)->setText("0.8");
        QPushButton* save = nullptr;
        for (auto* b : tabs->widget(2)->findChildren<QPushButton*>()) if (b->text() == "Save game settings") save = b;
        QVERIFY(save); QTest::mouseClick(save, Qt::LeftButton);
        QFile updated(root + "/options.txt"); QVERIFY(updated.open(QIODevice::ReadOnly));
        QCOMPARE(Levoria::InstanceSync::parseOptions(updated.readAll()).value("music"), QString("0.8"));
        QVERIFY(!dialog.property("gameSettingsDirty").toBool());
        const auto previewDirectory = qEnvironmentVariable("LEVORIA_PREVIEW_DIR");
        if (!previewDirectory.isEmpty()) {
            QVERIFY(QDir().mkpath(previewDirectory));
            for (int tab = 0; tab < tabs->count(); ++tab) {
                tabs->setCurrentIndex(tab); QCoreApplication::processEvents();
                QVERIFY(dialog.grab().save(QDir(previewDirectory).filePath(QStringLiteral("tools-%1.png").arg(tab))));
            }
        }
        QVERIFY(dialog.prepareToClose());
    }
    void closesWithNoInstances()
    {
        QTemporaryDir temporary;
        const auto oldDirectory = QDir::currentPath();
        QVERIFY(QDir::setCurrent(temporary.path()));
        {
            Levoria::ToolsWidget dialog([] { return QList<Levoria::ToolInstance>{}; }, {});
            dialog.show(); QCoreApplication::processEvents(); QVERIFY(dialog.prepareToClose());
        }
        QVERIFY(QDir::setCurrent(oldDirectory));
    }
};
QTEST_MAIN(LevoriaToolsTest)
#include "LevoriaTools_test.moc"
