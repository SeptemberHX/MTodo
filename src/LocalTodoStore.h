#ifndef MTODO_LOCALTODOSTORE_H
#define MTODO_LOCALTODOSTORE_H

#include <QList>
#include <QString>
#include <QDate>
#include "TodoItem.h"

// Local-only todos: live in ~/.mtodo/local.json, never synced to any backend.
// Each entry records { id, name, date, createdAt, done } and is considered
// for display only when its `date` matches today (or the date asked for).
namespace LocalTodoStore {

QString defaultPath();

// Returns all local todos (done and undone) for `date`, with unfinished
// items sorted before finished ones.
QList<TodoItem> loadForDate(const QDate &date);

// Create a new local todo for `date`.
void add(const QString &name, const QDate &date);

// Flip the done flag on a local todo (persisted).
void setDone(const QString &id, bool done);

// Permanently remove a local todo by id.
void remove(const QString &id);

} // namespace LocalTodoStore

#endif
