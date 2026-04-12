#ifndef MTODO_FRAMELESSCONTROLLER_H
#define MTODO_FRAMELESSCONTROLLER_H

#include <QObject>
#include <QPoint>
#include <QRect>
#include <QSize>

class QMouseEvent;
class QPropertyAnimation;
class QTimer;
class QWidget;

// Owns all frameless-window behaviour: drag-to-move, edge resize (Win32
// NCHITTEST / Linux startSystemResize), edge snap + auto-hide, and the
// minimise-to-pill animation. The host widget delegates its mouse/native/
// show/resize events here and connects to the signals to toggle content
// visibility and blur effects.
class FramelessController : public QObject {
    Q_OBJECT
public:
    enum DockEdge { DockNone = 0, DockLeft = 1, DockRight = 2, DockTop = 3 };

    explicit FramelessController(QWidget *host, QObject *parent = nullptr);

    // --- State queries ------------------------------------------------------
    bool isMinimized() const { return minimized_; }
    bool isAnimating() const { return animating_; }
    bool isDocked()    const { return dockedEdge_ != DockNone; }
    DockEdge dockedEdge() const { return dockedEdge_; }

    // The expanded geometry saved before the last collapse. Used by the
    // host for persistence.
    QRect expandedGeometry() const;

    // --- Restore from persisted state ---------------------------------------
    void restoreState(const QRect &geometry, DockEdge edge, bool minimized);

    // --- Actions ------------------------------------------------------------
    void setMinimized(bool on);
    void toggleMinimized();

    // --- Delegated event handlers -------------------------------------------
    // Return true = event consumed, host should return early.
    bool handleMousePress(QMouseEvent *e);
    bool handleMouseMove(QMouseEvent *e);
    bool handleMouseRelease(QMouseEvent *e);
    bool handleDoubleClick(QMouseEvent *e);
    bool handleNativeEvent(const QByteArray &eventType, void *message,
                           qintptr *result);
    void handleShowEvent();
    void handleResizeEvent(const QSize &newSize);

signals:
    // Collapse starting — host should hide children.
    void contentShouldHide();
    // Expand finished — host should show children + re-apply blur.
    void contentShouldShow();
    // Any state that affects persistence changed (geometry, dock, minimized).
    void stateChanged();

private slots:
    void checkAutoHide();

private:
    void snapToEdges();
    QRect dockedMiniRect(int miniW, int miniH) const;

    QWidget *host_;

    bool minimized_  = false;
    bool animating_  = false;
    bool dragging_   = false;
    QPoint dragOffset_;

    DockEdge dockedEdge_ = DockNone;
    QRect savedGeometry_;
    qint64 outsideSinceMs_ = 0;

    QPropertyAnimation *currentAnim_ = nullptr;
    QTimer *hoverTimer_ = nullptr;

    // Cross-DPI size preservation.
    QSize lockedPhysicalSize_;
    bool inScreenChange_      = false;
    bool screenHookInstalled_ = false;
};

#endif
