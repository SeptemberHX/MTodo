#include "FramelessController.h"

#include <QApplication>
#include <QDateTime>
#include <QEasingCurve>
#include <QMouseEvent>
#include <QPropertyAnimation>
#include <QScreen>
#include <QTimer>
#include <QWidget>
#include <QWindow>

#ifdef Q_OS_WIN
#  include <windows.h>
#  include <windowsx.h>
#endif

#ifndef Q_OS_WIN
#include <Qt>
static Qt::Edges resizeEdgesForPos(const QRect &rect, const QPoint &pos,
                                   int bw) {
    const bool left   = pos.x() >= 0 && pos.x() < bw;
    const bool right  = pos.x() <= rect.width()  && pos.x() >= rect.width()  - bw;
    const bool top    = pos.y() >= 0 && pos.y() < bw;
    const bool bottom = pos.y() <= rect.height() && pos.y() >= rect.height() - bw;
    if ((left || right) && (top || bottom)) return Qt::Edges();
    Qt::Edges edges;
    if (left)   edges |= Qt::LeftEdge;
    if (right)  edges |= Qt::RightEdge;
    if (top)    edges |= Qt::TopEdge;
    if (bottom) edges |= Qt::BottomEdge;
    return edges;
}
#endif

// Mini pill dimensions (logical px).
static constexpr int kMiniW = 96;
static constexpr int kMiniH = 44;

FramelessController::FramelessController(QWidget *host, QObject *parent)
    : QObject(parent), host_(host) {
    hoverTimer_ = new QTimer(this);
    hoverTimer_->setInterval(100);
    connect(hoverTimer_, &QTimer::timeout, this, &FramelessController::checkAutoHide);
}

QRect FramelessController::expandedGeometry() const {
    if (minimized_ || animating_)
        return savedGeometry_;
    return host_->geometry();
}

void FramelessController::restoreState(const QRect &geometry, DockEdge edge,
                                       bool minimized) {
    if (geometry.isValid()) {
        host_->resize(geometry.size());
        host_->move(geometry.topLeft());
        savedGeometry_ = geometry;
    }
    if (edge >= DockLeft && edge <= DockTop) {
        dockedEdge_ = edge;
        if (!hoverTimer_->isActive()) hoverTimer_->start();
    }
    if (minimized) {
        QTimer::singleShot(0, this, [this]() { setMinimized(true); });
    }
}

// ---------- Minimize / expand animation ------------------------------------

void FramelessController::setMinimized(bool on) {
    if (on == minimized_ && !animating_) return;
    if (on == minimized_) return; // already animating toward this state

    if (currentAnim_) {
        currentAnim_->stop();
        currentAnim_ = nullptr;
    }

    if (on && !minimized_ && !animating_) {
        savedGeometry_ = host_->geometry();
    }

    minimized_ = on;
    animating_ = true;

    emit contentShouldHide();
    host_->setMinimumSize(0, 0);
    host_->setMaximumSize(QWIDGETSIZE_MAX, QWIDGETSIZE_MAX);

    QRect endRect;
    if (on) {
        endRect = dockedMiniRect(kMiniW, kMiniH);
    } else {
        endRect = savedGeometry_.isValid()
                      ? savedGeometry_
                      : QRect(host_->geometry().topLeft(), QSize(300, 400));
    }

    auto *anim = new QPropertyAnimation(host_, "geometry", this);
    anim->setDuration(220);
    anim->setStartValue(host_->geometry());
    anim->setEndValue(endRect);
    anim->setEasingCurve(QEasingCurve::OutCubic);
    connect(anim, &QPropertyAnimation::finished, this, [this]() {
        animating_ = false;
        currentAnim_ = nullptr;

        if (minimized_) {
            host_->setMinimumSize(kMiniW, kMiniH);
            host_->setMaximumSize(kMiniW, kMiniH);
        } else {
            host_->setMinimumSize(220, 220);
            host_->setMaximumSize(QWIDGETSIZE_MAX, QWIDGETSIZE_MAX);
            lockedPhysicalSize_ = host_->size() * host_->devicePixelRatioF();
            emit contentShouldShow();
        }
        emit stateChanged();
        host_->update();
    });
    currentAnim_ = anim;
    anim->start(QAbstractAnimation::DeleteWhenStopped);
    host_->update();
}

void FramelessController::toggleMinimized() {
    setMinimized(!minimized_);
}

// ---------- Snap / dock / auto-hide ----------------------------------------

void FramelessController::snapToEdges() {
    QScreen *scr = host_->screen();
    if (!scr) { dockedEdge_ = DockNone; hoverTimer_->stop(); return; }
    const QRect avail = scr->availableGeometry();
    const int threshold = 20;
    const QRect g = host_->geometry();
    DockEdge newEdge = DockNone;
    QRect newGeom = g;

    if (g.left() - avail.left() <= threshold) {
        newEdge = DockLeft;
        newGeom.moveLeft(avail.left());
    } else if (avail.right() - g.right() <= threshold) {
        newEdge = DockRight;
        newGeom.moveRight(avail.right());
    } else if (g.top() - avail.top() <= threshold) {
        newEdge = DockTop;
        newGeom.moveTop(avail.top());
    }

    if (newEdge != DockNone) {
        host_->setGeometry(newGeom);
        dockedEdge_ = newEdge;
        if (!minimized_) savedGeometry_ = newGeom;
        if (!hoverTimer_->isActive()) hoverTimer_->start();
    } else {
        dockedEdge_ = DockNone;
        hoverTimer_->stop();
        outsideSinceMs_ = 0;
    }
    emit stateChanged();
}

QRect FramelessController::dockedMiniRect(int miniW, int miniH) const {
    QScreen *scr = host_->screen();
    if (!scr || dockedEdge_ == DockNone) {
        const QRect g = savedGeometry_.isValid() ? savedGeometry_
                                                 : host_->geometry();
        return QRect(g.right() - miniW + 1, g.top(), miniW, miniH);
    }
    const QRect avail = scr->availableGeometry();
    const QRect g = savedGeometry_.isValid() ? savedGeometry_
                                             : host_->geometry();
    switch (dockedEdge_) {
        case DockLeft: {
            int y = g.top() + (g.height() - miniH) / 2;
            y = qBound(avail.top(), y, avail.bottom() - miniH);
            return QRect(avail.left(), y, miniW, miniH);
        }
        case DockRight: {
            int y = g.top() + (g.height() - miniH) / 2;
            y = qBound(avail.top(), y, avail.bottom() - miniH);
            return QRect(avail.right() - miniW + 1, y, miniW, miniH);
        }
        case DockTop: {
            int x = g.left() + (g.width() - miniW) / 2;
            x = qBound(avail.left(), x, avail.right() - miniW);
            return QRect(x, avail.top(), miniW, miniH);
        }
        default:
            return QRect(g.right() - miniW + 1, g.top(), miniW, miniH);
    }
}

void FramelessController::checkAutoHide() {
    if (dockedEdge_ == DockNone) return;
    if (QApplication::activePopupWidget()) return;
    const QPoint cursor = QCursor::pos();
    const bool inside = host_->geometry().contains(cursor);

    if (!minimized_) {
        if (!inside) {
            const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
            if (outsideSinceMs_ == 0) {
                outsideSinceMs_ = nowMs;
            } else if (nowMs - outsideSinceMs_ >= 60) {
                setMinimized(true);
                outsideSinceMs_ = 0;
            }
        } else {
            outsideSinceMs_ = 0;
        }
    } else {
        if (inside) {
            setMinimized(false);
            outsideSinceMs_ = 0;
        }
    }
}

// ---------- Delegated event handlers ---------------------------------------

bool FramelessController::handleMousePress(QMouseEvent *e) {
    if (e->button() == Qt::LeftButton) {
#ifndef Q_OS_WIN
        // On Linux, try native edge resize first; fall through to drag if
        // the press isn't on an edge or startSystemResize fails.
        if (!minimized_ && host_->windowHandle()) {
            const Qt::Edges edges =
                resizeEdgesForPos(host_->rect(), e->position().toPoint(), 6);
            if (edges != Qt::Edges() &&
                host_->windowHandle()->startSystemResize(edges)) {
                return true; // consumed by the window manager
            }
        }
#endif
        dragging_ = true;
        dragOffset_ = e->globalPosition().toPoint() -
                      host_->frameGeometry().topLeft();
    }
    return false; // don't consume — let the host propagate
}

bool FramelessController::handleMouseMove(QMouseEvent *e) {
#ifndef Q_OS_WIN
    if (!dragging_ && !minimized_) {
        const Qt::Edges edges =
            resizeEdgesForPos(host_->rect(), e->position().toPoint(), 6);
        if (edges == Qt::LeftEdge || edges == Qt::RightEdge)
            host_->setCursor(Qt::SizeHorCursor);
        else if (edges == Qt::TopEdge || edges == Qt::BottomEdge)
            host_->setCursor(Qt::SizeVerCursor);
        else
            host_->unsetCursor();
    }
#endif
    if (dragging_ && (e->buttons() & Qt::LeftButton)) {
        host_->move(e->globalPosition().toPoint() - dragOffset_);
    }
    return false;
}

bool FramelessController::handleMouseRelease(QMouseEvent *e) {
    if (dragging_ && e->button() == Qt::LeftButton) {
        dragging_ = false;
        snapToEdges();
    }
    return false;
}

bool FramelessController::handleDoubleClick(QMouseEvent *e) {
    if (minimized_ && e->button() == Qt::LeftButton) {
        dragging_ = false;
        setMinimized(false);
        return true; // consumed
    }
    return false;
}

bool FramelessController::handleNativeEvent(
        const QByteArray &eventType, void *message, qintptr *result) {
#ifdef Q_OS_WIN
    if (eventType == "windows_generic_MSG") {
        MSG *msg = static_cast<MSG *>(message);
        if (minimized_) return false;
        if (msg->message == WM_NCHITTEST) {
            const int bw = 6;
            POINT pt{ GET_X_LPARAM(msg->lParam), GET_Y_LPARAM(msg->lParam) };
            RECT wr;
            GetWindowRect(reinterpret_cast<HWND>(host_->winId()), &wr);
            const int x = pt.x - wr.left;
            const int y = pt.y - wr.top;
            const int w = wr.right - wr.left;
            const int h = wr.bottom - wr.top;
            const bool left   = x >= 0 && x < bw;
            const bool right  = x <= w && x >= w - bw;
            const bool top    = y >= 0 && y < bw;
            const bool bottom = y <= h && y >= h - bw;
            if ((left || right) && (top || bottom)) {
                // corners: fall through
            } else if (left)   { *result = HTLEFT;   return true; }
            else if (right)    { *result = HTRIGHT;  return true; }
            else if (top)      { *result = HTTOP;    return true; }
            else if (bottom)   { *result = HTBOTTOM; return true; }
        }
    }
#else
    Q_UNUSED(eventType);
    Q_UNUSED(message);
    Q_UNUSED(result);
#endif
    return false;
}

void FramelessController::handleShowEvent() {
    if (!screenHookInstalled_ && host_->windowHandle()) {
        lockedPhysicalSize_ = host_->size() * host_->devicePixelRatioF();
        connect(host_->windowHandle(), &QWindow::screenChanged, this,
                [this](QScreen *scr) {
            if (!scr || !lockedPhysicalSize_.isValid()) return;
            const qreal dpr = scr->devicePixelRatio();
            const QSize newLogical(
                qRound(lockedPhysicalSize_.width()  / dpr),
                qRound(lockedPhysicalSize_.height() / dpr));
            if (newLogical != host_->size()) {
                inScreenChange_ = true;
                host_->resize(newLogical);
                inScreenChange_ = false;
            }
        });
        screenHookInstalled_ = true;
    }
}

void FramelessController::handleResizeEvent(const QSize &newSize) {
    if (!inScreenChange_ && !animating_) {
        const qreal dpr = host_->devicePixelRatioF();
        lockedPhysicalSize_ = QSize(qRound(newSize.width()  * dpr),
                                    qRound(newSize.height() * dpr));
    }
}
