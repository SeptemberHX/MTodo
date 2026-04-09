#include "ReminderStore.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStringList>

namespace ReminderStore {

QString path() {
    return QDir::homePath() + "/.mtodo/notified.json";
}

static QJsonObject loadRoot() {
    QFile f(path());
    if (!f.open(QIODevice::ReadOnly)) return {};
    const auto doc = QJsonDocument::fromJson(f.readAll());
    f.close();
    return doc.isObject() ? doc.object() : QJsonObject{};
}

QSet<QString> loadForDate(const QDate &date) {
    const auto root = loadRoot();
    const auto arr = root.value(date.toString(Qt::ISODate)).toArray();
    QSet<QString> out;
    for (const auto &v : arr) out.insert(v.toString());
    return out;
}

void saveForDate(const QDate &date, const QSet<QString> &ids) {
    QJsonObject root = loadRoot();
    QJsonArray arr;
    for (const auto &id : ids) arr.append(id);
    root[date.toString(Qt::ISODate)] = arr;

    // Prune entries older than 3 days.
    const QDate cutoff = date.addDays(-3);
    QStringList stale;
    for (auto it = root.begin(); it != root.end(); ++it) {
        const QDate d = QDate::fromString(it.key(), Qt::ISODate);
        if (d.isValid() && d < cutoff) stale << it.key();
    }
    for (const auto &k : stale) root.remove(k);

    const QString p = path();
    QDir().mkpath(QFileInfo(p).absolutePath());
    QFile f(p);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return;
    f.write(QJsonDocument(root).toJson());
    f.close();
}

} // namespace ReminderStore
