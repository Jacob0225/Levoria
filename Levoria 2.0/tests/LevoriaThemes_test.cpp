// SPDX-License-Identifier: GPL-3.0-only
#include <QtTest>
#include <QTemporaryDir>
#ifndef Q_MOC_RUN
#include "levoria/ThemeCatalog.h"
#include "ui/themes/LevoriaTheme.h"
#endif
class LevoriaThemesTest : public QObject {
    Q_OBJECT
private slots:
    void allV1Palettes()
    {
        for (const auto& id : {"light", "oled", "retro", "sapphire", "amethyst", "sunset", "aurora", "nord", "cherry-cola", "slate", "rose-gold", "obsidian-gold", "cherry-blossom"}) {
            QVERIFY(levoriaPalettes.contains(id));
            LevoriaTheme theme(id);
            QVERIFY(theme.colorScheme().color(QPalette::Text).isValid());
            QVERIFY(!theme.appStyleSheet().contains("PRIMARYTEXT"));
        }
        LevoriaTheme gold("obsidian-gold");
        QCOMPARE(gold.colorScheme().color(QPalette::Highlight), QColor("#d8b46c"));
    }
    void importExportAndLegacyDefaults()
    {
        QTemporaryDir temp;
        const auto path = temp.filePath("theme.json");
        QJsonObject original{{"type", "revoria-theme"}, {"schemaVersion", 2}, {"name", "Old theme"},
            {"baseTheme", "amethyst"}, {"palette", QJsonObject{{"brand", "#abcdef"}, {"glassOpacity", 73}}}};
        QFile file(path); QVERIFY(file.open(QIODevice::WriteOnly)); file.write(QJsonDocument(original).toJson()); file.close();
        QString error;
        const auto theme = Levoria::readTheme(path, &error);
        QVERIFY2(!theme.isEmpty(), qPrintable(error));
        QCOMPARE(theme.value("palette").toObject().value("brand").toString(), QString("#abcdef"));
        QCOMPARE(theme.value("palette").toObject().value("glassOpacity").toInt(), 73);
        QCOMPARE(theme.value("palette").toObject().value("surface1").toString(), QString("#0d0714"));
        QVERIFY(Levoria::writeTheme(path, theme, &error));
        QCOMPARE(Levoria::readTheme(path), theme);
        const auto mapped = Levoria::nativeThemeColors(theme);
        LevoriaTheme native("custom-test", "Custom", "#42e686", mapped);
        QCOMPARE(native.colorScheme().color(QPalette::Highlight), QColor("#abcdef"));
    }
    void rejectsUnsafeOrFutureThemes()
    {
        QJsonObject theme{{"type", "revoria-theme"}, {"schemaVersion", 4}, {"name", "Test"}, {"palette", Levoria::defaultV1Palette()}};
        QVERIFY(Levoria::validTheme(theme));
        auto colors = theme.value("palette").toObject(); colors.insert("brand", "url(file:///private)"); theme.insert("palette", colors);
        QVERIFY(!Levoria::validTheme(theme));
        theme.insert("palette", Levoria::defaultV1Palette()); theme.insert("schemaVersion", 99);
        QVERIFY(!Levoria::validTheme(theme));
    }
};
QTEST_MAIN(LevoriaThemesTest)
#include "LevoriaThemes_test.moc"
