#ifndef MTODO_THEME_H
#define MTODO_THEME_H

#include <QColor>
#include <QString>

// Centralised colour palette so every widget reads named tokens instead
// of scattering `if (dark)` branches with hex literals. Two presets
// (dark / light); custom palettes can be added later.
struct Theme {
    bool isDark = true;

    // --- Text ---------------------------------------------------------------
    QColor textPrimary;           // main body text
    QColor textSecondary;         // meta / time / project info
    QColor textMuted;             // status bar, less-important info
    QColor textAccent;            // section headers, non-today date label
    QColor textPlaceholder;       // input placeholder

    // --- Surfaces -----------------------------------------------------------
    QColor panelBodyRgb;          // panel fill (alpha applied per-site)
    QColor panelEdge;             // luminous / subtle border
    QColor acrylicTint;           // DWM backdrop tint (dark: dark blue, light: soft blue)

    // --- Controls -----------------------------------------------------------
    QColor iconColor;
    QColor buttonHoverBg;
    QColor buttonPressBg;
    QColor inputBg;
    QColor inputBorder;
    QColor inputBorderHover;
    QColor itemHoverBg;
    QColor separator;

    // --- Checkbox -----------------------------------------------------------
    QColor cbBorder;
    QColor cbBorderHover;
    QColor cbBg;
    QColor cbBgHover;

    // --- Menu ---------------------------------------------------------------
    QColor menuBgOpaque;
    QColor menuBorderOpaque;
    QColor menuBorderTranslucent;
    QColor menuHoverBg;
    QColor menuHoverFg;
    QColor menuSep;

    // --- Priority row colours -----------------------------------------------
    QColor priorityVeryHigh;
    QColor priorityHigh;
    QColor priorityLow;
    QColor priorityVeryLow;
    QColor doneText;
    QColor deleteBtn;

    // --- Overdue / pill -----------------------------------------------------
    QColor overdueLabel;
    QColor overdueCount;
    QColor pillCaption;

    // --- Section labels -----------------------------------------------------
    QColor localLabel;
    QColor dateLabelToday;
    QColor dateLabelOther;

    // --- Helpers ------------------------------------------------------------
    static QString rgba(const QColor &c) {
        return QStringLiteral("rgba(%1,%2,%3,%4)")
            .arg(c.red()).arg(c.green()).arg(c.blue()).arg(c.alpha());
    }
    static QString rgb(const QColor &c) {
        return QStringLiteral("rgb(%1,%2,%3)")
            .arg(c.red()).arg(c.green()).arg(c.blue());
    }

    // --- Presets -------------------------------------------------------------
    static Theme dark() {
        Theme t;
        t.isDark = true;
        t.textPrimary      = QColor(240, 244, 250, 230);
        t.textSecondary    = QColor(200, 212, 228, 160);
        t.textMuted        = QColor(255, 255, 255, 140);
        t.textAccent       = QColor(143, 183, 226, 220);
        t.textPlaceholder  = QColor(180, 195, 215, 140);
        t.panelBodyRgb     = QColor(18, 24, 36);
        t.panelEdge        = QColor(255, 255, 255);
        t.acrylicTint      = QColor(30, 40, 55, 18);
        t.iconColor        = QColor("#E6EDF5");
        t.buttonHoverBg    = QColor(255, 255, 255, 28);
        t.buttonPressBg    = QColor(255, 255, 255, 18);
        t.inputBg          = QColor(255, 255, 255, 22);
        t.inputBorder      = QColor("#3A4552");
        t.inputBorderHover = QColor("#4A5665");
        t.itemHoverBg      = QColor(255, 255, 255, 22);
        t.separator        = QColor(255, 255, 255, 35);
        t.cbBorder         = QColor("#3A4552");
        t.cbBorderHover    = QColor("#4A5665");
        t.cbBg             = QColor("#1C2330");
        t.cbBgHover        = QColor("#222A38");
        t.menuBgOpaque          = QColor(28, 34, 46);
        t.menuBorderOpaque      = QColor(47, 57, 69);
        t.menuBorderTranslucent = QColor(255, 255, 255, 30);
        t.menuHoverBg      = QColor(255, 255, 255, 22);
        t.menuHoverFg      = QColor("#FFFFFF");
        t.menuSep          = QColor(255, 255, 255, 20);
        t.priorityVeryHigh = QColor(255, 106, 94);
        t.priorityHigh     = QColor(255, 170, 80);
        t.priorityLow      = QColor(168, 186, 206);
        t.priorityVeryLow  = QColor(128, 145, 163);
        t.doneText         = QColor(140, 152, 168);
        t.deleteBtn        = QColor(200, 210, 225, 140);
        t.overdueLabel     = QColor(255, 118, 100, 180);
        t.overdueCount     = QColor(255, 118, 100, 255);
        t.pillCaption      = QColor(240, 244, 250, 240);
        t.localLabel       = QColor(143, 183, 226, 220);
        t.dateLabelToday   = QColor(230, 237, 245, 220);
        t.dateLabelOther   = QColor(143, 183, 226, 230);
        return t;
    }

    static Theme light() {
        Theme t;
        t.isDark = false;
        t.textPrimary      = QColor(25, 28, 35, 230);
        t.textSecondary    = QColor(60, 75, 95, 170);
        t.textMuted        = QColor(0, 0, 0, 100);
        t.textAccent       = QColor(40, 100, 170, 200);
        t.textPlaceholder  = QColor(100, 115, 135, 160);
        t.panelBodyRgb     = QColor(240, 245, 252);
        t.panelEdge        = QColor(0, 0, 0);
        t.acrylicTint      = QColor(220, 232, 245, 55);
        t.iconColor        = QColor("#2A3342");
        t.buttonHoverBg    = QColor(0, 0, 0, 14);
        t.buttonPressBg    = QColor(0, 0, 0, 8);
        t.inputBg          = QColor(0, 0, 0, 8);
        t.inputBorder      = QColor("#C0CDD8");
        t.inputBorderHover = QColor("#90A0B0");
        t.itemHoverBg      = QColor(0, 0, 0, 10);
        t.separator        = QColor(0, 0, 0, 18);
        t.cbBorder         = QColor("#C0CDD8");
        t.cbBorderHover    = QColor("#90A0B0");
        t.cbBg             = QColor(255, 255, 255, 180);
        t.cbBgHover        = QColor(240, 245, 250, 220);
        t.menuBgOpaque          = QColor(245, 248, 252);
        t.menuBorderOpaque      = QColor(200, 210, 220);
        t.menuBorderTranslucent = QColor(0, 0, 0, 20);
        t.menuHoverBg      = QColor(0, 0, 0, 12);
        t.menuHoverFg      = QColor("#000000");
        t.menuSep          = QColor(0, 0, 0, 15);
        t.priorityVeryHigh = QColor(210, 50, 40);
        t.priorityHigh     = QColor(200, 120, 20);
        t.priorityLow      = QColor(110, 130, 155);
        t.priorityVeryLow  = QColor(140, 155, 175);
        t.doneText         = QColor(160, 170, 185);
        t.deleteBtn        = QColor(80, 90, 105, 140);
        t.overdueLabel     = QColor(210, 60, 45, 200);
        t.overdueCount     = QColor(210, 60, 45, 255);
        t.pillCaption      = QColor(25, 30, 42, 230);
        t.localLabel       = QColor(40, 100, 170, 200);
        t.dateLabelToday   = QColor(30, 40, 55, 200);
        t.dateLabelOther   = QColor(40, 100, 170, 210);
        return t;
    }
};

#endif
