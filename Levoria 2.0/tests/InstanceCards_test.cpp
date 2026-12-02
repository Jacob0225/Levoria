// SPDX-License-Identifier: GPL-3.0-only
#include <QtTest>
#include <QPainter>
#include <QStandardItemModel>
#include <QWidget>
#include "ui/instanceview/InstanceDelegate.h"

class InstanceCardsTest : public QObject {
    Q_OBJECT
private slots:
    void fillsArtworkWithoutStretching_data()
    {
        QTest::addColumn<bool>("compact");
        QTest::addColumn<int>("dpr");
        QTest::newRow("large") << false << 1;
        QTest::newRow("compact") << true << 1;
        QTest::newRow("hidpi") << false << 2;
    }
    void fillsArtworkWithoutStretching()
    {
        QFETCH(bool, compact);
        QFETCH(int, dpr);
        // A small, wide image must cover the square by cropping the side bands.
        QImage source(64, 32, QImage::Format_RGB32);
        source.fill(Qt::green);
        QPainter sourcePainter(&source);
        sourcePainter.fillRect(0, 0, 16, 32, Qt::red);
        sourcePainter.fillRect(48, 0, 16, 32, Qt::blue);
        sourcePainter.end();
        QStandardItemModel model(1, 1);
        model.setData(model.index(0, 0), QIcon(QPixmap::fromImage(source)), Qt::DecorationRole);
        QWidget view;
        view.setProperty("levoriaCards", true);
        view.setProperty("compactCards", compact);
        QStyleOptionViewItem option;
        option.initFrom(&view);
        option.widget = &view;
        option.rect = QRect(0, 0, compact ? 350 : 210, compact ? 90 : 270);
        option.decorationSize = QSize(182, 182);
        QImage output(option.rect.size() * dpr, QImage::Format_ARGB32_Premultiplied);
        output.setDevicePixelRatio(dpr);
        output.fill(Qt::transparent);
        QPainter painter(&output);
        ListViewDelegate delegate;
        delegate.paint(&painter, option, model.index(0, 0));
        painter.end();
        const int middleY = compact ? 44 : 104;
        const int rightX = compact ? 67 : 191;
        QCOMPARE(output.pixelColor(17 * dpr, middleY * dpr), QColor(Qt::green));
        QCOMPARE(output.pixelColor(rightX * dpr, middleY * dpr), QColor(Qt::green));
        // Rounded artwork corners must not leak the image into the card border.
        QVERIFY(output.pixelColor(13 * dpr, (compact ? 15 : 13) * dpr) != QColor(Qt::green));
    }
};
QTEST_MAIN(InstanceCardsTest)
#include "InstanceCards_test.moc"
