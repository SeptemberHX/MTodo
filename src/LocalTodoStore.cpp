#include "LocalTodoStore.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QDateTime>
#include <QUuid>
#include <algorithm>

namespace LocalTodoStore {

static QString g_overridePath;
static int g_retainDays = 30;

void setOverridePath(const QString &path) {
    g_overridePath = path.trimmed();
}

void setRetainDays(int days) {
    g_retainDays = qBound(1, days, 30);
}

QString defaultPath() {
    if (!g_overridePath.isEmpty()) return g_overridePath;
    return QDir::homePath() + "/.mtodo/local.json";
}

static QJsonArray loadAll() {
    QFile f(defaultPath());
    if (!f.open(QIODevice::ReadOnly)) return {};
    const auto doc = QJsonDocument::fromJson(f.readAll());
    f.close();
    return doc.array();
}

static void saveAll(const QJsonArray &arr) {
    // Purge completed items older than 30 days to keep the file small.
    const QString cutoff =
        QDate::currentDate().addDays(-g_retainDays).toString(Qt::ISODate);
    QJsonArray pruned;
    for (const auto &v : arr) {
        const auto o = v.toObject();
        if (o.value("done").toBool()) {
            const QString doneAt = o.value("doneAt").toString();
            if (!doneAt.isEmpty() && doneAt < cutoff) continue;
        }
        pruned.append(v);
    }

    const QString path = defaultPath();
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return;
    f.write(QJsonDocument(pruned).toJson());
    f.close();
}

QList<TodoItem> loadForDate(const QDate &date) {
    QList<TodoItem> out;
    const QString want = date.toString(Qt::ISODate);
    for (const auto &v : loadAll()) {
        const auto o = v.toObject();
        const bool done = o.value("done").toBool();
        if (!done) {
            // Undone: keep if its target date is the requested date.
            if (o.value("date").toString() != want) continue;
        } else {
            // Done: keep only if completed on the requested date and
            // within the retention window.
            const QString doneAt = o.value("doneAt").toString();
            if (doneAt.isEmpty()) continue;
            QDate completedOn = QDateTime::fromString(doneAt, Qt::ISODate).date();
            if (!completedOn.isValid())
                completedOn = QDate::fromString(doneAt, Qt::ISODate);
            if (completedOn != date) continue;
            const QDate cutoff = QDate::currentDate().addDays(-g_retainDays);
            if (completedOn < cutoff) continue;
        }

        TodoItem t;
        t.id = o.value("id").toString();
        t.name = o.value("name").toString();
        t.projectName = QStringLiteral("本地");
        t.priority = 5;
        t.local = true;
        t.done = done;

        const QString startStr = o.value("startTime").toString();
        if (!startStr.isEmpty()) {
            t.startTime = QDateTime::fromString(startStr, Qt::ISODate);
            t.hasSpecificTime = o.value("hasSpecificTime").toBool(true);
        }
        out.append(t);
    }
    // Keep insertion order within each group, undone first then done.
    std::stable_sort(out.begin(), out.end(),
                     [](const TodoItem &a, const TodoItem &b) {
                         return !a.done && b.done;
                     });
    return out;
}

QList<TodoItem> loadOverdue(const QDate &beforeDate) {
    QList<TodoItem> out;
    const QString cutoff = beforeDate.toString(Qt::ISODate);
    for (const auto &v : loadAll()) {
        const auto o = v.toObject();
        if (o.value("done").toBool()) continue;
        const QString dateStr = o.value("date").toString();
        if (dateStr.isEmpty() || dateStr >= cutoff) continue;

        TodoItem t;
        t.id = o.value("id").toString();
        t.name = o.value("name").toString();
        t.projectName = QStringLiteral("本地");
        t.priority = 5;
        t.local = true;
        t.done = false;
        const QString startStr = o.value("startTime").toString();
        if (!startStr.isEmpty()) {
            t.startTime = QDateTime::fromString(startStr, Qt::ISODate);
            t.hasSpecificTime = o.value("hasSpecificTime").toBool(true);
        } else {
            // Untimed item: set startTime to midnight of the target date
            // so the row widget can detect it as overdue via date comparison.
            const QDate d = QDate::fromString(dateStr, Qt::ISODate);
            if (d.isValid()) t.startTime = QDateTime(d, QTime(0, 0));
        }
        out.append(t);
    }
    return out;
}

void add(const QString &name, const QDate &date, const QTime &time) {
    auto arr = loadAll();
    QJsonObject o;
    o["id"] = QUuid::createUuid().toString(QUuid::WithoutBraces);
    o["name"] = name;
    o["date"] = date.toString(Qt::ISODate);
    o["createdAt"] = QDateTime::currentDateTime().toString(Qt::ISODate);
    o["done"] = false;
    if (time.isValid()) {
        const QDateTime start(date, time);
        o["startTime"] = start.toString(Qt::ISODate);
        o["hasSpecificTime"] = true;
    }
    arr.append(o);
    saveAll(arr);
}

void setDone(const QString &id, bool done) {
    auto arr = loadAll();
    QJsonArray next;
    for (const auto &v : arr) {
        auto o = v.toObject();
        if (o.value("id").toString() == id) {
            o["done"] = done;
            if (done) {
                o["doneAt"] = QDateTime::currentDateTime().toString(Qt::ISODate);
            } else {
                o.remove("doneAt");
            }
        }
        next.append(o);
    }
    saveAll(next);
}

void remove(const QString &id) {
    auto arr = loadAll();
    QJsonArray next;
    for (const auto &v : arr) {
        const auto o = v.toObject();
        if (o.value("id").toString() == id) continue;
        next.append(o);
    }
    saveAll(next);
}

} // namespace LocalTodoStore
