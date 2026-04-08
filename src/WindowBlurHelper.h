#ifndef MTODO_WINDOWBLURHELPER_H
#define MTODO_WINDOWBLURHELPER_H

#include <QWidget>

namespace WindowBlurHelper {
    void enableBlurBehind(QWidget *widget, bool dark);
    void disableBlurBehind(QWidget *widget);
}

#endif
