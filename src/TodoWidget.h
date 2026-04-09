#ifndef MTODO_TODOWIDGET_H
#define MTODO_TODOWIDGET_H

#include <QWidget>
#include <QDate>
#include <QDateTime>
#include <QHash>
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
class QFileSystemWatcher;
class QSystemTrayIcon;
class QPropertyAnimation;
class ITodoBackend;
class CountBadge;
class DeepSeekClient;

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
    bool eventFilter(QObject *watched, QEvent *e) override;
    bool nativeEvent(const QByteArray &eventType, void *message, qintptr *result) override;

private slots:
    void refresh();
    void openMenu();
    void openSettings();
    void onQuickAdd();
    void onAiParse();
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
    void updateDateLabel();
    QListWidget *makeListWidget();
    QRect dockedMiniRect(int miniW, int miniH) const;
    QColor badgeColor() const;

    // Currently viewed day (defaults to today; prev/next day buttons move it).
    QDate viewDate_;

    Config cfg_;
    BackendFactory factory_;
    ITodoBackend *backend_ = nullptr;

    QLabel *titleLabel_;
    QToolButton *openKodboxButton_;
    QToolButton *minimizeButton_;
    QToolButton *menuButton_;
    CountBadge *badge_;
    QLabel *dateLabel_ = nullptr;       // "今天 04/09" / "明天 04/10" / ...
    QToolButton *prevDayBtn_ = nullptr;
    QToolButton *nextDayBtn_ = nullptr;
    QLabel *overdueLabel_ = nullptr;    // "逾期 N"
    QListWidget *overdueList_ = nullptr;
    QFrame *overdueSeparator_ = nullptr;
    QListWidget *list_;        // backend / synced items in range
    QListWidget *localList_;   // local-only items
    QLabel *localSectionLabel_;
    QFrame *separator_;
    QLineEdit *quickAdd_;
    QToolButton *aiParseBtn_ = nullptr;
    QToolButton *refreshBtn_ = nullptr;
    DeepSeekClient *deepseek_ = nullptr;
    QLabel *statusLabel_;
    QTimer *timer_;
    QTimer *reminderTimer_ = nullptr;
    QTimer *persistTimer_ = nullptr;
    QFileSystemWatcher *localFileWatcher_ = nullptr;
    QTimer *localFileDebounce_ = nullptr;
    QSystemTrayIcon *tray_ = nullptr;

    // Reminder state. todayRemoteItems_ is always populated with items
    // for QDate::currentDate() regardless of viewDate_, so reminders
    // fire even when the user is viewing yesterday or tomorrow.
    QList<TodoItem> lastRemoteItems_;   // items for the VIEWED date
    QList<TodoItem> todayRemoteItems_;  // items for TODAY (reminder source)
    QSet<QString> notifiedIds_;
    // "Snooze 10 min" puts the id here with a target time; the reminder
    // check refuses to fire again until that moment has passed.
    QHash<QString, QDateTime> snoozedUntil_;

    int count_ = 0;
    int overdueCount_ = 0;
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
