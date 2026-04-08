#ifndef MTODO_APPICON_H
#define MTODO_APPICON_H

#include <QIcon>
#include <QPixmap>
#include <QPainter>
#include <QColor>

// Build the app icon (a blue rounded square with a white checkmark) at
// `size` px. Used by: the main window's setWindowIcon() so it shows up
// in Task Manager / Alt-Tab, the system tray, and the About dialog.
inline QIcon makeAppIcon(int size = 64) {
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setBrush(QColor(45, 127, 211));
    p.setPen(Qt::NoPen);
    p.drawRoundedRect(QRectF(2, 2, size - 4, size - 4),
                      size / 6.0, size / 6.0);

    QPen pen(Qt::white, size / 10.0);
    pen.setCapStyle(Qt::RoundCap);
    pen.setJoinStyle(Qt::RoundJoin);
    p.setPen(pen);
    p.drawLine(QPointF(size * 0.28, size * 0.52),
               QPointF(size * 0.44, size * 0.68));
    p.drawLine(QPointF(size * 0.44, size * 0.68),
               QPointF(size * 0.72, size * 0.34));
    return QIcon(pm);
}

// Multi-resolution variant so the taskbar / Alt-Tab / Task Manager thumb
// all pick a crisp version.
inline QIcon makeAppIconMulti() {
    QIcon icon;
    for (int sz : {16, 24, 32, 48, 64, 128, 256}) {
        icon.addPixmap(makeAppIcon(sz).pixmap(sz, sz));
    }
    return icon;
}

#endif
