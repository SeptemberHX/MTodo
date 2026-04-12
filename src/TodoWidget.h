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
#include "FramelessController.h"
#include "Theme.h"

class QLabel;
class QListWidget;
class QTimer;
class QToolButton;
class QLineEdit;
class QFrame;
class QFileSystemWatcher;
class QSystemTrayIcon;
class ITodoBackend;
class CountBadge;
class QuickAddService;
class ReminderService;
class TodoRepository;

class TodoWidget : public QWidget {
    Q_OBJECT
public:
    using BackendFactory = std::function<ITodoBackend *(const Config &)>;

    TodoWidget(Config cfg, BackendFactory factory, QWidget *parent = nullptr);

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

private:
    void openSettingsOnPage(int page);
    void applyItems(const QList<TodoItem> &remoteItems,
                    const QList<TodoItem> &localItems);
    void populateList(QListWidget *list, const QList<TodoItem> &items);
    void rebuildBackend();
    void setContentVisible(bool visible);
    void saveWindowState();
    void updateDateLabel();
    void setupTray();
    void applyTheme();
    void paintPill(QPainter &p);
    QColor badgeColor() const;

    // Currently viewed day (defaults to today; prev/next day buttons move it).
    QDate viewDate_;
    bool followingToday_ = true; // auto-advance on midnight rollover

    Config cfg_;
    Theme theme_;
    BackendFactory factory_;
    ITodoBackend *backend_ = nullptr;
    FramelessController *frameless_ = nullptr;
    TodoRepository *repo_ = nullptr;

    QLabel *titleLabel_;
    QToolButton *openKodboxButton_;
    QToolButton *minimizeButton_;
    QToolButton *menuButton_;
    CountBadge *badge_;
    QLabel *dateLabel_ = nullptr;
    QToolButton *prevDayBtn_ = nullptr;
    QToolButton *nextDayBtn_ = nullptr;
    QListWidget *list_;
    QListWidget *localList_;
    QLabel *localSectionLabel_;
    QFrame *separator_;
    QLineEdit *quickAdd_;
    QToolButton *aiParseBtn_ = nullptr;
    QToolButton *refreshBtn_ = nullptr;
    QuickAddService *quickAddSvc_ = nullptr;
    ReminderService *reminders_ = nullptr;
    QLabel *statusLabel_;
    QTimer *timer_;
    QTimer *persistTimer_ = nullptr;
    QSystemTrayIcon *tray_ = nullptr;

    // lastRemoteItems_ kept for the expand-from-pill path in
    // contentShouldShow; the repo owns the authoritative copy.
    QList<TodoItem> lastRemoteItems_;

    int count_ = 0;
    int overdueCount_ = 0;
    int topPriority_ = 5;
    bool blurApplied_ = false;
    bool quitting_ = false;
    bool localListWasVisible_ = false;
};

#endif
