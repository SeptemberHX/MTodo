#ifndef MTODO_REMINDERSTORE_H
#define MTODO_REMINDERSTORE_H

#include <QDate>
#include <QSet>
#include <QString>

// Persisted set of task ids that have already fired a reminder, keyed by
// ISO date. Lives at ~/.mtodo/notified.json. Entries older than 3 days are
// pruned on every save so the file doesn't grow forever.
namespace ReminderStore {

QString path();
QSet<QString> loadForDate(const QDate &date);
void saveForDate(const QDate &date, const QSet<QString> &ids);

} // namespace ReminderStore

#endif
