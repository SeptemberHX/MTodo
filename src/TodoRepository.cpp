#include "TodoRepository.h"

#include <QDate>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QTimer>

#include "ITodoBackend.h"
#include "LocalTodoStore.h"

TodoRepository::TodoRepository(QObject *parent)
    : QObject(parent), viewDate_(QDate::currentDate()) {
    fileDebounce_ = new QTimer(this);
    fileDebounce_->setSingleShot(true);
    fileDebounce_->setInterval(300);
    connect(fileDebounce_, &QTimer::timeout,
            this, &TodoRepository::onLocalFileChanged);

    setupFileWatcher();
}

void TodoRepository::setBackend(ITodoBackend *b) {
    backend_ = b;
}

void TodoRepository::setViewDate(const QDate &date) {
    viewDate_ = date;
}

void TodoRepository::setupFileWatcher() {
    fileWatcher_ = new QFileSystemWatcher(this);

    const QString localPath = LocalTodoStore::defaultPath();
    const QFileInfo fi(localPath);
    const QString dir = fi.absolutePath();
    QDir().mkpath(dir);
    fileWatcher_->addPath(dir);
    if (fi.exists()) fileWatcher_->addPath(localPath);

    connect(fileWatcher_, &QFileSystemWatcher::directoryChanged,
            this, [this](const QString &) {
        const QString path = LocalTodoStore::defaultPath();
        if (QFile::exists(path) &&
            !fileWatcher_->files().contains(path)) {
            fileWatcher_->addPath(path);
        }
        fileDebounce_->start();
    });

    connect(fileWatcher_, &QFileSystemWatcher::fileChanged,
            this, [this](const QString &path) {
        if (!fileWatcher_->files().contains(path)) {
            QTimer::singleShot(200, this, [this, path]() {
                if (fileWatcher_ && QFile::exists(path))
                    fileWatcher_->addPath(path);
            });
        }
        fileDebounce_->start();
    });
}

void TodoRepository::resetFileWatcher() {
    if (fileWatcher_) {
        QStringList old = fileWatcher_->files() + fileWatcher_->directories();
        if (!old.isEmpty()) fileWatcher_->removePaths(old);
    }
    const QString localPath = LocalTodoStore::defaultPath();
    const QFileInfo fi(localPath);
    const QString dir = fi.absolutePath();
    QDir().mkpath(dir);
    fileWatcher_->addPath(dir);
    if (fi.exists()) fileWatcher_->addPath(localPath);
}

void TodoRepository::onLocalFileChanged() {
    localItems_ = LocalTodoStore::loadForDate(viewDate_);
    localOverdueItems_ = LocalTodoStore::loadOverdue(QDate::currentDate());
    emit dataChanged();
}

void TodoRepository::refresh() {
    emit refreshStarted();

    const QDate date = viewDate_;
    const QDate today = QDate::currentDate();
    localItems_ = LocalTodoStore::loadForDate(date);
    localOverdueItems_ = LocalTodoStore::loadOverdue(QDate::currentDate());

    if (!backend_) {
        remoteItems_.clear();
        emit dataChanged();
        return;
    }

    backend_->fetchTodosForDate(date,
        [this, date, today](const QList<TodoItem> &items, const QString &err) {
            if (!err.isEmpty()) {
                remoteItems_.clear();
                emit refreshError(err);
                emit dataChanged();
                return;
            }
            remoteItems_ = items;
            if (date == today) {
                todayRemoteItems_ = items;
            }
            emit dataChanged();
        });

    // Background-fetch today for reminders when viewing a non-today date.
    // Emit dataChanged so ReminderService gets the fresh today data.
    if (date != today) {
        backend_->fetchTodosForDate(today,
            [this](const QList<TodoItem> &items, const QString &) {
                todayRemoteItems_ = items;
                emit dataChanged();
            });
    }
}

void TodoRepository::setDone(const QString &id, bool isLocal, bool done,
                             DoneCallback cb) {
    if (isLocal) {
        LocalTodoStore::setDone(id, done);
        cb(true, {});
        return;
    }
    if (!backend_) {
        cb(false, QStringLiteral("未连接后台"));
        return;
    }
    backend_->setTaskDone(id, done,
        [this, id, done, cb](bool ok, const QString &err) {
            if (ok && done) {
                // Eagerly purge from caches.
                remoteItems_.removeIf(
                    [&id](const TodoItem &t) { return t.id == id; });
                todayRemoteItems_.removeIf(
                    [&id](const TodoItem &t) { return t.id == id; });
            }
            cb(ok, err);
        });
}

void TodoRepository::removeLocal(const QString &id) {
    LocalTodoStore::remove(id);
    // File watcher will trigger a refresh, but also update immediately.
    localItems_ = LocalTodoStore::loadForDate(viewDate_);
    localOverdueItems_ = LocalTodoStore::loadOverdue(QDate::currentDate());
    emit dataChanged();
}
