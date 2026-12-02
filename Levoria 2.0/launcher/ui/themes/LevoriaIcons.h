// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <QApplication>
#include <QIconEngine>
#include <QPainter>

class LevoriaNavigationIcon : public QIconEngine {
public:
    explicit LevoriaNavigationIcon(QString name) : m_name(std::move(name)) {}
    QIconEngine* clone() const override { return new LevoriaNavigationIcon(m_name); }
    void paint(QPainter* painter, const QRect& rect, QIcon::Mode mode, QIcon::State state) override
    {
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        painter->translate(rect.topLeft());
        painter->scale(rect.width() / 24.0, rect.height() / 24.0);
        const auto palette = QApplication::palette();
        painter->setPen(QPen(palette.color(mode == QIcon::Disabled ? QPalette::Disabled : QPalette::Active,
                                          state == QIcon::On ? QPalette::Highlight : QPalette::Text), 1.7, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter->setBrush(Qt::NoBrush);
        if (m_name == "launch") {
            painter->drawPolygon(QPolygonF{QPointF(7, 4), QPointF(20, 12), QPointF(7, 20)});
        } else if (m_name == "worlds") {
            painter->drawEllipse(QRectF(2, 2, 20, 20));
            painter->drawPolygon(QPolygonF{QPointF(16, 7), QPointF(13, 14), QPointF(7, 17), QPointF(10, 10)});
        } else if (m_name == "new") {
            painter->drawLine(QPointF(12, 4), QPointF(12, 20));
            painter->drawLine(QPointF(4, 12), QPointF(20, 12));
        } else if (m_name == "screenshots") {
            painter->drawRoundedRect(QRectF(2, 3, 20, 18), 3, 3);
            painter->drawEllipse(QRectF(6, 6, 3, 3));
            painter->drawPolyline(QPolygonF{QPointF(3, 17), QPointF(9, 12), QPointF(13, 16), QPointF(17, 11), QPointF(21, 16)});
        } else if (m_name == "files") {
            painter->drawRoundedRect(QRectF(5, 2, 14, 20), 2, 2);
            painter->drawLine(QPointF(9, 8), QPointF(15, 8));
            painter->drawLine(QPointF(9, 12), QPointF(15, 12));
            painter->drawLine(QPointF(9, 16), QPointF(13, 16));
        } else if (m_name == "accounts") {
            painter->drawEllipse(QRectF(4, 3, 7, 7));
            painter->drawEllipse(QRectF(15, 5, 5, 5));
            painter->drawArc(QRectF(2, 12, 12, 14), 0, 180 * 16);
            painter->drawArc(QRectF(13, 13, 9, 11), 0, 180 * 16);
        } else if (m_name == "sync") {
            painter->drawArc(QRectF(3, 3, 18, 18), 25 * 16, 135 * 16);
            painter->drawArc(QRectF(3, 3, 18, 18), 205 * 16, 135 * 16);
            painter->drawPolyline(QPolygonF{QPointF(17, 2), QPointF(21, 6), QPointF(16, 7)});
            painter->drawPolyline(QPolygonF{QPointF(7, 22), QPointF(3, 18), QPointF(8, 17)});
        } else if (m_name == "themes") {
            painter->drawEllipse(QRectF(2, 2, 20, 20));
            for (const auto& point : {QPointF(8, 7), QPointF(15, 7), QPointF(7, 14), QPointF(15, 15)})
                painter->drawEllipse(point, 1.5, 1.5);
        } else if (m_name == "help") {
            painter->drawEllipse(QRectF(2, 2, 20, 20));
            painter->drawArc(QRectF(9, 6, 6, 6), 0, 180 * 16);
            painter->drawLine(QPointF(15, 9), QPointF(12, 13));
            painter->drawPoint(QPointF(12, 17));
        } else {
            for (int n = 0; n < 3; ++n) {
                const int y = 5 + n * 7;
                painter->drawLine(QPointF(3, y), QPointF(21, y));
                painter->setBrush(palette.color(QPalette::Window));
                painter->drawRoundedRect(QRectF(n == 1 ? 14 : 6, y - 2.5, 4, 5), 1, 1);
            }
        }
        painter->restore();
    }
    QPixmap pixmap(const QSize& size, QIcon::Mode mode, QIcon::State state) override
    {
        QPixmap result(size);
        result.fill(Qt::transparent);
        QPainter painter(&result);
        paint(&painter, QRect(QPoint(), size), mode, state);
        return result;
    }
private:
    QString m_name;
};
