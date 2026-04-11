#ifndef MTODO_FROSTEDMENU_H
#define MTODO_FROSTEDMENU_H

#include <QApplication>
#include <QMenu>
#include "WindowBlurHelper.h"

// Apply MPaste-style frosted blur + QSS to a QMenu. Inline so header-only.
inline void applyFrostedMenu(QMenu *menu, bool dark = true) {
    if (!menu) return;
    const bool opaque = WindowBlurHelper::useOpaqueFallback();
    if (!opaque && dark) {
        menu->setAttribute(Qt::WA_TranslucentBackground);
        menu->setWindowFlags(menu->windowFlags() | Qt::FramelessWindowHint |
                             Qt::NoDropShadowWindowHint);
    }
    menu->setFont(QApplication::font());

    const QString bg = opaque
        ? (dark ? QStringLiteral("rgb(28,34,46)")
                : QStringLiteral("rgb(245,248,252)"))
        : QStringLiteral("transparent");
    const QString border = opaque
        ? (dark ? QStringLiteral("rgb(47,57,69)")
                : QStringLiteral("rgb(200,210,220)"))
        : (dark ? QStringLiteral("rgba(255,255,255,30)")
                : QStringLiteral("rgba(0,0,0,20)"));
    const QString fg       = dark ? QStringLiteral("#D6DEE8")  : QStringLiteral("#1C2330");
    const QString hoverBg  = dark ? QStringLiteral("rgba(255,255,255,22)")
                                  : QStringLiteral("rgba(0,0,0,12)");
    const QString hoverFg  = dark ? QStringLiteral("#FFFFFF")  : QStringLiteral("#000000");
    const QString sep      = dark ? QStringLiteral("rgba(255,255,255,20)")
                                  : QStringLiteral("rgba(0,0,0,15)");

    menu->setStyleSheet(QStringLiteral(
        "QMenu { background-color: %1; border: 1px solid %2;"
        "  border-radius: 8px; padding: 6px 0; color: %3; font-size: 13px; }"
        "QMenu::item { padding: 6px 28px 6px 16px; border-radius: 6px;"
        "  margin: 1px 6px; color: %3; }"
        "QMenu::item:selected { background-color: %4; color: %5; }"
        "QMenu::separator { height: 1px; background: %6; margin: 4px 12px; }"
    ).arg(bg, border, fg, hoverBg, hoverFg, sep));

    if (!opaque && dark) {
        QObject::connect(menu, &QMenu::aboutToShow, menu, [menu]() {
            WindowBlurHelper::enableBlurBehind(menu, true);
        });
    }
}

#endif
