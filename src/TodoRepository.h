#ifndef MTODO_TODOREPOSITORY_H
#define MTODO_TODOREPOSITORY_H

#include <QDate>
#include <QList>
#include <QObject>
#include <QString>
#include <functional>

#include "TodoItem.h"

class QFileSystemWatcher;
class QTimer;
class ITodoBackend;

// Single source of truth for todo data. Owns the backend pointer, the
// local-file watcher, the view-date, and the item caches. TodoWidget
// connects to dataChanged() and renders — it never calls the backend or
// reads the JSON file directly.
class TodoRepository : public QObject {
    Q_OBJECT
public:
    explicit TodoRepository(QObject *parent = nullptr);

    void setBackend(ITodoBackend *b);
    ITodoBackend *backend() const { return backend_; }

    void setViewDate(const QDate &date);
    QDate viewDate() const { return viewDate_; }

    // Trigger a fetch from backend + local store.
    void refresh();

    // Re-target the file watcher after LocalTodoStore::setOverridePath().
    void resetFileWatcher();

    // Mark a task done/undone. Routes to backend or LocalTodoStore.
    // `cb` is called with (ok, error) for UI revert-on-failure.
    using DoneCallback = std::function<void(bool ok, const QString &err)>;
    void setDone(const QString &id, bool isLocal, bool done, DoneCallback cb);

    // Remove a local task permanently.
    void removeLocal(const QString &id);

    // Cached data — valid after dataChanged() fires.
    const QList<TodoItem> &remoteItems()       const { return remoteItems_; }
    const QList<TodoItem> &todayRemoteItems()  const { return todayRemoteItems_; }
    const QList<TodoItem> &localItems()        const { return localItems_; }
    const QList<TodoItem> &localOverdueItems() const { return localOverdueItems_; }

signals:
    void refreshStarted();
    void dataChanged();      // remote + local caches updated
    void refreshError(const QString &error);

private slots:
    void onLocalFileChanged();

private:
    void setupFileWatcher();

    ITodoBackend *backend_ = nullptr;
    QDate viewDate_;

    QList<TodoItem> remoteItems_;        // items for viewDate_
    QList<TodoItem> todayRemoteItems_;   // items for today (reminder source)
    QList<TodoItem> localItems_;         // local items for viewDate_
    QList<TodoItem> localOverdueItems_;  // undone locals from past dates

    QFileSystemWatcher *fileWatcher_ = nullptr;
    QTimer *fileDebounce_ = nullptr;
};

#endif
