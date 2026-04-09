#ifndef MTODO_TODOWIDGET_H
#define MTODO_TODOWIDGET_H

#include <QWidget>
#include <QList>
#include <QSet>
#include <QString>
#include <functional>
#include "TodoItem.h"
#include "Config.h"

class QLabel;
class QListWidget;
class QTimer;
class QToolButton;
class QLineEdit;
class QFrame;
class QSystemTrayIcon;
class QPropertyAnimation;
class ITodoBackend;
class CountBadge;

class TodoWidget : public QWidget {
    Q_OBJECT
public:
    using BackendFactory = std::function<ITodoBackend *(const Config &)>;

    TodoWidget(Config cfg, BackendFactory factory, QWidget *parent = nullptr);

    enum DockEdge { DockNone, DockLeft, DockRight, DockTop };

protected:
    void showEvent(QShowEvent *e) override;
    void paintEvent(QPaintEvent *e) override;
    void closeEvent(QCloseEvent *e) override;
    void hideEvent(QHideEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void resizeEvent(QResizeEvent *e) override;
    void moveEvent(QMoveEvent *e) override;
    bool nativeEvent(const QByteArray &eventType, void *message, qintptr *result) override;

private slots:
    void refresh();
    void openMenu();
    void openSettings();
    void onQuickAdd();
    void toggleMinimized();
    void checkDueReminders();
    void checkAutoHide();

private:
    void applyItems(const QList<TodoItem> &remoteItems,
                    const QList<TodoItem> &localItems);
    void populateList(QListWidget *list, const QList<TodoItem> &items);
    void rebuildBackend();
    void setMinimizedMode(bool minimized);
    void setContentVisible(bool visible);
    void snapToEdges();
    void updateExpandedMask();
    void saveWindowState();
    QRect dockedMiniRect(int miniW, int miniH) const;
    QColor badgeColor() const;

    Config cfg_;
    BackendFactory factory_;
    ITodoBackend *backend_ = nullptr;

    QLabel *titleLabel_;
    QToolButton *openKodboxButton_;
    QToolButton *minimizeButton_;
    QToolButton *menuButton_;
    CountBadge *badge_;
    QListWidget *list_;        // backend / synced items
    QListWidget *localList_;   // local-only items
    QLabel *localSectionLabel_;
    QFrame *separator_;
    QLineEdit *quickAdd_;
    QLabel *statusLabel_;
    QTimer *timer_;
    QTimer *reminderTimer_ = nullptr;
    QTimer *persistTimer_ = nullptr;
    QSystemTrayIcon *tray_ = nullptr;

    // Reminder state.
    QList<TodoItem> lastRemoteItems_;
    QSet<QString> notifiedIds_;

    int count_ = 0;
    int topPriority_ = 5;
    QPoint dragOffset_;
    bool dragging_ = false;
    bool blurApplied_ = false;

    // Size preservation across DPI changes (dragging between monitors).
    QSize lockedPhysicalSize_;  // physical pixels we want to maintain
    bool  inScreenChange_ = false;
    bool  screenHookInstalled_ = false;

    // Minimized (pill-only) mode — double-click restores.
    bool  minimized_ = false;
    bool  animating_ = false;
    bool  quitting_ = false;   // set by the Exit menu so hide/close actually let us exit
    QRect savedGeometry_;
    QPropertyAnimation *currentAnim_ = nullptr;
    bool localListWasVisible_ = false;

    // Edge-dock + auto-hide.
    DockEdge dockedEdge_ = DockNone;
    QTimer *hoverTimer_ = nullptr;
    qint64 outsideSinceMs_ = 0;
};

#endif
