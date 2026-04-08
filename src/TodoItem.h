#ifndef MTODO_TODOITEM_H
#define MTODO_TODOITEM_H

#include <QString>
#include <QDateTime>

struct TodoItem {
    QString id;
    QString name;
    QString projectId;
    QString projectName;
    QDateTime startTime;   // null if not set
    QDateTime endTime;     // null if not set
    bool hasSpecificTime = false;
    // 1=very-high, 2=high, 5=normal, 8=low, 9=very-low (iCal-style)
    int priority = 5;
    // "ready" / "doing" / "finished" / "closed"
    QString status;
    // True for locally-stored todos that live only in the app (not synced
    // to any remote backend). Checking them marks them done locally.
    bool local = false;
    // Done flag (currently used only for local items; backend items are
    // already filtered to undone before reaching the UI).
    bool done = false;
};

#endif
