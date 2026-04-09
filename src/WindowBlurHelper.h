#ifndef MTODO_WINDOWBLURHELPER_H
#define MTODO_WINDOWBLURHELPER_H

#include <QWidget>

namespace WindowBlurHelper {
    // roundCorners: true → DWM clips the HWND to rounded corners (~8 px).
    //               false → DWM doesn't round. Caller is expected to supply
    //               its own shape via QWidget::setMask().
    void enableBlurBehind(QWidget *widget, bool dark, bool roundCorners = true);
    void disableBlurBehind(QWidget *widget);

    // Ubuntu has no equivalent of the Windows DWM acrylic path used by this
    // app, so frosted surfaces need an opaque painted fallback there.
    bool useOpaqueFallback();
}

#endif
