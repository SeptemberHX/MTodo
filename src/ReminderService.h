#ifndef MTODO_REMINDERSERVICE_H
#define MTODO_REMINDERSERVICE_H

#include <QDate>
#include <QDateTime>
#include <QHash>
#include <QList>
#include <QObject>
#include <QSet>
#include <QString>

#include "TodoItem.h"

class QTimer;
class ITodoBackend;

// Manages the "is it time to remind?" state machine, independent of the
// main widget. The host feeds it candidate items and a backend pointer;
// the service owns the notifiedIds, snoozedUntil map, the 30-s poll
// timer, and the ReminderToast lifecycle.
//
// Signals let the host react (refresh after mark-done, show status, etc.)
// without the service knowing about the widget layout.
class ReminderService : public QObject {
    Q_OBJECT
public:
    explicit ReminderService(QObject *parent = nullptr);

    void setBackend(ITodoBackend *b) { backend_ = b; }
    void setBaseUrl(const QString &url) { baseUrl_ = url; }
    void setDark(bool d) { dark_ = d; }

    // Call whenever the candidate item lists change (refresh, check, etc.).
    void updateCandidates(const QList<TodoItem> &remoteItems,
                          const QList<TodoItem> &localItems);

signals:
    // Emitted after a toast's "完成" button successfully marks a task
    // done on the backend / local store. Host should refresh().
    void taskMarkedDone(const QString &id, bool isLocal);
    // Status text for the host to show in its status bar.
    void statusMessage(const QString &text);
    // Emitted when a local toast's "打开" is clicked — the host should
    // bring its main window to the front (the service doesn't own the UI).
    void bringToFrontRequested();

private slots:
    void check();

private:
    void showToast(const TodoItem &t);

    ITodoBackend *backend_ = nullptr;
    QString baseUrl_;
    bool dark_ = true;
    QTimer *timer_ = nullptr;

    QList<TodoItem> candidates_;
    QSet<QString> notifiedIds_;
    QHash<QString, QDateTime> snoozedUntil_;
    QDate lastNotifiedDate_;
};

#endif
