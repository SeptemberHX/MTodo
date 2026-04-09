#include "IconFactory.h"

#include <QPainter>
#include <QPen>
#include <QPixmap>
#include <QPointF>

namespace IconFactory {

QIcon shrinkIcon(int logicalSize, const QColor &color) {
    QIcon icon;
    for (int ratio : {1, 2, 3}) {
        const int sz = logicalSize * ratio;
        QPixmap pm(sz, sz);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing);

        QPen pen(color, sz / 14.0);
        pen.setCapStyle(Qt::RoundCap);
        pen.setJoinStyle(Qt::RoundJoin);
        p.setPen(pen);

        const qreal s   = sz;
        const qreal m   = s * 0.5;
        const qreal pad = s * 0.15;
        const qreal gap = s * 0.05;
        const qreal arm = s * 0.22;

        const QPointF tipA(m - gap, m - gap);
        p.drawLine(QPointF(pad, pad), tipA);
        p.drawLine(tipA, QPointF(tipA.x() - arm, tipA.y()));
        p.drawLine(tipA, QPointF(tipA.x(), tipA.y() - arm));

        const QPointF tipB(m + gap, m + gap);
        p.drawLine(QPointF(s - pad, s - pad), tipB);
        p.drawLine(tipB, QPointF(tipB.x() + arm, tipB.y()));
        p.drawLine(tipB, QPointF(tipB.x(), tipB.y() + arm));

        p.end();
        icon.addPixmap(pm);
    }
    return icon;
}

QIcon calendarIcon(int logicalSize, const QColor &color) {
    QIcon icon;
    for (int ratio : {1, 2, 3}) {
        const int sz = logicalSize * ratio;
        QPixmap pm(sz, sz);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing);

        QPen pen(color, sz / 13.0);
        pen.setCapStyle(Qt::RoundCap);
        pen.setJoinStyle(Qt::RoundJoin);
        p.setPen(pen);
        p.setBrush(Qt::NoBrush);

        const qreal s = sz;
        const qreal left  = s * 0.16;
        const qreal right = s * 0.84;
        const qreal top   = s * 0.28;
        const qreal bot   = s * 0.84;
        const qreal r     = s * 0.09;
        p.drawRoundedRect(QRectF(left, top, right - left, bot - top), r, r);

        p.drawLine(QPointF(s * 0.32, s * 0.14), QPointF(s * 0.32, s * 0.32));
        p.drawLine(QPointF(s * 0.68, s * 0.14), QPointF(s * 0.68, s * 0.32));

        p.drawLine(QPointF(left + s * 0.06, s * 0.44),
                   QPointF(right - s * 0.06, s * 0.44));

        p.end();
        icon.addPixmap(pm);
    }
    return icon;
}

QIcon menuIcon(int logicalSize, const QColor &color) {
    QIcon icon;
    for (int ratio : {1, 2, 3}) {
        const int sz = logicalSize * ratio;
        QPixmap pm(sz, sz);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing);

        QPen pen(color, sz / 12.0);
        pen.setCapStyle(Qt::RoundCap);
        p.setPen(pen);

        const qreal s = sz;
        const qreal left  = s * 0.22;
        const qreal right = s * 0.78;
        p.drawLine(QPointF(left, s * 0.32), QPointF(right, s * 0.32));
        p.drawLine(QPointF(left, s * 0.50), QPointF(right, s * 0.50));
        p.drawLine(QPointF(left, s * 0.68), QPointF(right, s * 0.68));

        p.end();
        icon.addPixmap(pm);
    }
    return icon;
}

} // namespace IconFactory
