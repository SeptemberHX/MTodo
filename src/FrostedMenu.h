#ifndef MTODO_FROSTEDMENU_H
#define MTODO_FROSTEDMENU_H

#include <QApplication>
#include <QMenu>
#include "WindowBlurHelper.h"

// Apply MPaste-style frosted blur + QSS to a QMenu. Inline so header-only.
inline void applyFrostedMenu(QMenu *menu) {
    if (!menu) return;
    menu->setAttribute(Qt::WA_TranslucentBackground);
    menu->setWindowFlags(menu->windowFlags() | Qt::FramelessWindowHint |
                         Qt::NoDropShadowWindowHint);
    // Propagate the application font (Microsoft YaHei) — top-level popups
    // don't automatically inherit fonts from their parent widget.
    menu->setFont(QApplication::font());
    menu->setStyleSheet(QStringLiteral(
        "QMenu {"
        "   background-color: transparent;"
        "   border: 1px solid rgba(255, 255, 255, 30);"
        "   border-radius: 8px;"
        "   padding: 6px 0px;"
        "   color: #D6DEE8;"
        "   font-size: 13px;"
        "}"
        "QMenu::item {"
        "   padding: 6px 28px 6px 16px;"
        "   border-radius: 6px;"
        "   margin: 1px 6px;"
        "   color: #D6DEE8;"
        "}"
        "QMenu::item:selected {"
        "   background-color: rgba(255, 255, 255, 22);"
        "   color: #FFFFFF;"
        "}"
        "QMenu::separator {"
        "   height: 1px;"
        "   background: rgba(255, 255, 255, 20);"
        "   margin: 4px 12px;"
        "}"));
    QObject::connect(menu, &QMenu::aboutToShow, menu, [menu]() {
        WindowBlurHelper::enableBlurBehind(menu, true);
    });
}

#endif
