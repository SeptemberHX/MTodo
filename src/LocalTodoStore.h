#ifndef MTODO_LOCALTODOSTORE_H
#define MTODO_LOCALTODOSTORE_H

#include <QList>
#include <QString>
#include <QDate>
#include <QTime>
#include "TodoItem.h"

// Local-only todos: live in ~/.mtodo/local.json, never synced to any backend.
// Each entry records { id, name, date, createdAt, done } and is considered
// for display only when its `date` matches today (or the date asked for).
namespace LocalTodoStore {

QString defaultPath();

// Override the JSON file path at runtime (e.g. to a file inside a synced
// folder). Empty string restores the default ~/.mtodo/local.json.
void setOverridePath(const QString &path);

// How many days to keep completed items (default 30). Set from Config.
void setRetainDays(int days);

// Returns all local todos (done and undone) for `date`, with unfinished
// items sorted before finished ones.
QList<TodoItem> loadForDate(const QDate &date);

// Returns undone local todos whose target date is strictly before
// `beforeDate` — i.e. overdue items.
QList<TodoItem> loadOverdue(const QDate &beforeDate);

// Create a new local todo for `date`. When `time` is valid the item
// records a specific clock time (surfaces in the UI and triggers
// reminders) — pass an invalid QTime for "no specific time".
void add(const QString &name, const QDate &date,
         const QTime &time = QTime());

// Flip the done flag on a local todo (persisted).
void setDone(const QString &id, bool done);

// Permanently remove a local todo by id.
void remove(const QString &id);

} // namespace LocalTodoStore

#endif
