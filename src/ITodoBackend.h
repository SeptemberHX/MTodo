#ifndef MTODO_ITODOBACKEND_H
#define MTODO_ITODOBACKEND_H

#include <QObject>
#include <QList>
#include <functional>
#include "TodoItem.h"

// Abstraction so we can later swap KodBox for another backend.
class ITodoBackend : public QObject {
    Q_OBJECT
public:
    explicit ITodoBackend(QObject *parent = nullptr) : QObject(parent) {}
    ~ITodoBackend() override = default;

    using FetchCallback = std::function<void(const QList<TodoItem> &items, const QString &error)>;

    // Fetch todos whose time range intersects the given local date.
    // Unfinished/undated tasks are excluded by the default implementation of filters.
    virtual void fetchTodosForDate(const QDate &date, FetchCallback cb) = 0;

    using SetDoneCallback = std::function<void(bool ok, const QString &error)>;

    // Mark a backend task done/undone. Default implementation reports
    // "unsupported" so the UI can refuse state changes.
    virtual void setTaskDone(const QString &id, bool done, SetDoneCallback cb) {
        Q_UNUSED(id);
        Q_UNUSED(done);
        cb(false, QStringLiteral("当前后台不支持修改任务状态"));
    }
};

#endif
