#include "WindowBlurHelper.h"

#include <QFile>

#ifdef Q_OS_WIN
#include <dwmapi.h>
#include <windows.h>

namespace {

enum ACCENT_STATE {
    ACCENT_DISABLED = 0,
    ACCENT_ENABLE_BLURBEHIND = 3,
    ACCENT_ENABLE_ACRYLICBLURBEHIND = 4
};

struct ACCENT_POLICY {
    ACCENT_STATE AccentState;
    DWORD AccentFlags;
    DWORD GradientColor;
    DWORD AnimationId;
};

enum WINDOWCOMPOSITIONATTRIB {
    WCA_ACCENT_POLICY = 19
};

struct WINDOWCOMPOSITIONATTRIBDATA {
    WINDOWCOMPOSITIONATTRIB Attrib;
    PVOID pvData;
    SIZE_T cbData;
};

typedef BOOL (WINAPI *pfnSetWindowCompositionAttribute)(HWND, WINDOWCOMPOSITIONATTRIBDATA*);

DWORD accentColorFromArgb(const QColor &color) {
    return (static_cast<DWORD>(color.alpha()) << 24)
        | (static_cast<DWORD>(color.blue()) << 16)
        | (static_cast<DWORD>(color.green()) << 8)
        | static_cast<DWORD>(color.red());
}

} // anonymous namespace
#endif

void WindowBlurHelper::disableBlurBehind(QWidget *widget) {
#ifdef Q_OS_WIN
    if (!widget) return;
    HWND hwnd = reinterpret_cast<HWND>(widget->winId());

    // Ensure Windows 11 doesn't draw a visible border/caption outline on the
    // bare HWND. DWMWA_BORDER_COLOR = DWMWA_COLOR_NONE.
    {
        constexpr DWORD DWMWA_BORDER_COLOR_ = 34;
        constexpr COLORREF DWMWA_COLOR_NONE_ = 0xFFFFFFFE;
        COLORREF border = DWMWA_COLOR_NONE_;
        DwmSetWindowAttribute(hwnd, DWMWA_BORDER_COLOR_, &border, sizeof(border));
        // Also make sure DWM doesn't round the HWND rect behind us.
        DWORD preference = 1; // DWMWCP_DONOTROUND
        DwmSetWindowAttribute(hwnd, 33, &preference, sizeof(preference));
    }

    auto user32 = GetModuleHandleW(L"user32.dll");
    if (!user32) return;
    auto setWCA = reinterpret_cast<pfnSetWindowCompositionAttribute>(
        GetProcAddress(user32, "SetWindowCompositionAttribute"));
    if (!setWCA) return;
    ACCENT_POLICY accent{};
    accent.AccentState = ACCENT_DISABLED;
    WINDOWCOMPOSITIONATTRIBDATA data{};
    data.Attrib = WCA_ACCENT_POLICY;
    data.pvData = &accent;
    data.cbData = sizeof(accent);
    setWCA(hwnd, &data);
#else
    Q_UNUSED(widget);
#endif
}

void WindowBlurHelper::enableBlurBehind(QWidget *widget, bool dark, bool roundCorners) {
#ifdef Q_OS_WIN
    if (!widget) return;
    HWND hwnd = reinterpret_cast<HWND>(widget->winId());

    MARGINS margins = {-1, -1, -1, -1};
    DwmExtendFrameIntoClientArea(hwnd, &margins);

    DWORD preference = roundCorners ? 2 /*DWMWCP_ROUND*/ : 1 /*DWMWCP_DONOTROUND*/;
    DwmSetWindowAttribute(hwnd, 33, &preference, sizeof(preference));

    // Hide the Windows 11 subtle border stroke around the HWND rect.
    {
        constexpr DWORD DWMWA_BORDER_COLOR_ = 34;
        constexpr COLORREF DWMWA_COLOR_NONE_ = 0xFFFFFFFE;
        COLORREF border = DWMWA_COLOR_NONE_;
        DwmSetWindowAttribute(hwnd, DWMWA_BORDER_COLOR_, &border, sizeof(border));
    }

    auto user32 = GetModuleHandleW(L"user32.dll");
    if (!user32) return;
    auto setWCA = reinterpret_cast<pfnSetWindowCompositionAttribute>(
        GetProcAddress(user32, "SetWindowCompositionAttribute"));
    if (!setWCA) return;

    // Light-mode tint boosted so the frosted effect is visible on light
    // desktops — alpha 20 was nearly invisible; 55 gives a soft cool wash.
    const QColor tint = dark ? QColor(30, 40, 55, 18) : QColor(220, 232, 245, 55);
    DWORD tintVal = accentColorFromArgb(tint);

    ACCENT_POLICY accent{};
    accent.AccentState = ACCENT_ENABLE_ACRYLICBLURBEHIND;
    accent.AccentFlags = 2;
    accent.GradientColor = tintVal;

    WINDOWCOMPOSITIONATTRIBDATA data{};
    data.Attrib = WCA_ACCENT_POLICY;
    data.pvData = &accent;
    data.cbData = sizeof(accent);
    setWCA(hwnd, &data);
#else
    Q_UNUSED(widget);
    Q_UNUSED(dark);
    Q_UNUSED(roundCorners);
#endif
}

bool WindowBlurHelper::useOpaqueFallback() {
#ifdef Q_OS_WIN
    return false;
#elif defined(Q_OS_LINUX)
    static const bool isUbuntu = []() {
        QFile f(QStringLiteral("/etc/os-release"));
        if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return false;
        const QByteArray text = f.readAll().toLower();
        return text.contains("\nid=ubuntu\n") ||
               text.startsWith("id=ubuntu\n") ||
               text.contains("\nid_like=ubuntu\n") ||
               text.contains("\nid_like=\"ubuntu\"") ||
               text.contains(" ubuntu ");
    }();
    return isUbuntu;
#else
    return false;
#endif
}
