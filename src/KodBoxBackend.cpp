#include "KodBoxBackend.h"

#include <QNetworkRequest>
#include <QNetworkReply>
#include <QNetworkCookie>
#include <QNetworkCookieJar>
#include <QUrl>
#include <QUrlQuery>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QJsonArray>
#include <QDateTime>
#include <QTimeZone>
#include <QJsonDocument>

static const char kUserAgent[] =
    "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 "
    "(KHTML, like Gecko) Chrome/138.0.0.0 Safari/537.36";

KodBoxBackend::KodBoxBackend(QString baseUrl, QString username, QString password, QObject *parent)
    : ITodoBackend(parent),
      baseUrl_(baseUrl.trimmed()),
      username_(std::move(username)),
      password_(std::move(password)) {
    while (baseUrl_.endsWith('/')) baseUrl_.chop(1);
}

QString KodBoxBackend::csrfTokenFromCookies() const {
    const QList<QNetworkCookie> cookies = nam_.cookieJar()->cookiesForUrl(QUrl(baseUrl_));
    for (const auto &c : cookies) {
        if (c.name() == "CSRF_TOKEN") return QString::fromUtf8(c.value());
    }
    return {};
}

void KodBoxBackend::login(std::function<void(bool, const QString &)> done) {
    const QString url = baseUrl_ + "/?user/index/loginSubmit&name=" +
                        QString::fromUtf8(QUrl::toPercentEncoding(username_)) +
                        "&password=" + QString::fromUtf8(QUrl::toPercentEncoding(password_));
    QNetworkRequest req{QUrl(url)};
    req.setHeader(QNetworkRequest::UserAgentHeader, kUserAgent);
    req.setRawHeader("X-Requested-With", "XMLHttpRequest");
    req.setRawHeader("Accept", "application/json, text/javascript, */*; q=0.01");

    QNetworkReply *reply = nam_.get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply, done]() {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            done(false, reply->errorString());
            return;
        }
        const auto bytes = reply->readAll();
        const auto doc = QJsonDocument::fromJson(bytes);
        if (!doc.isObject()) {
            done(false, "Login: invalid JSON response");
            return;
        }
        const auto obj = doc.object();
        if (obj.value("code").toBool() != true) {
            done(false, "Login failed: " + QString::fromUtf8(bytes));
            return;
        }
        accessToken_ = obj.value("info").toString();
        loggedIn_ = true;
        done(true, {});
    });
}

static int mapPriority(const QString &taskLevel) {
    if (taskLevel == "very-hight") return 1;
    if (taskLevel == "hight") return 2;
    if (taskLevel == "normal") return 5;
    if (taskLevel == "low") return 8;
    if (taskLevel == "very-low") return 9;
    return 5;
}

static QString mapStatus(const QString &s) {
    if (s == "0") return "ready";
    if (s == "1") return "finished";
    if (s == "2") return "doing";
    if (s == "3") return "closed";
    return {};
}

void KodBoxBackend::fetchTaskList(const QDate &date, FetchCallback cb) {
    const QString url = baseUrl_ + "/index.php";
    QNetworkRequest req{QUrl(url)};
    req.setHeader(QNetworkRequest::UserAgentHeader, kUserAgent);
    req.setHeader(QNetworkRequest::ContentTypeHeader,
                  "application/x-www-form-urlencoded; charset=UTF-8");
    req.setRawHeader("X-Requested-With", "XMLHttpRequest");
    req.setRawHeader("Accept", "application/json, text/javascript, */*; q=0.01");

    QUrlQuery form;
    form.addQueryItem("API_ROUTE", "plugin/project/taskListSelf");
    const QString csrf = csrfTokenFromCookies();
    if (!csrf.isEmpty()) form.addQueryItem("CSRF_TOKEN", csrf);

    const QByteArray body = form.toString(QUrl::FullyEncoded).toUtf8();
    QNetworkReply *reply = nam_.post(req, body);

    connect(reply, &QNetworkReply::finished, this, [this, reply, date, cb]() {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            cb({}, reply->errorString());
            return;
        }
        const auto doc = QJsonDocument::fromJson(reply->readAll());
        if (!doc.isObject()) { cb({}, "taskListSelf: invalid JSON"); return; }
        const auto root = doc.object();
        if (!root.value("code").toBool()) { cb({}, "taskListSelf: code=false"); return; }
        const auto data = root.value("data").toObject();
        const auto projects = data.value("project").toObject();
        const auto tasks = data.value("task").toObject();

        QList<TodoItem> result;

        // Refresh raw-task cache so setTaskDone can merge meta later.
        rawTasksById_.clear();
        for (auto it = tasks.begin(); it != tasks.end(); ++it) {
            rawTasksById_.insert(it.key(), it.value().toObject());
        }
        for (auto it = tasks.begin(); it != tasks.end(); ++it) {
            const auto t = it.value().toObject();
            if (t.value("isList").toString() == "1") continue; // kanban group
            const auto meta = t.value("metaInfo").toObject();

            TodoItem item;
            item.id = it.key();
            item.name = t.value("name").toString();
            item.projectId = t.value("projectID").toString();
            if (projects.contains(item.projectId)) {
                item.projectName = projects.value(item.projectId).toObject().value("name").toString();
            }
            // In this KodBox instance the top-level `status` is actually the
            // kanban column id, not completion state. The real "done" flag
            // lives in metaInfo.taskCheck ("1" = finished).
            const bool taskDone = meta.value("taskCheck").toString() == "1";
            item.status = taskDone ? "finished" : "doing";
            if (taskDone) continue;

            item.priority = mapPriority(meta.value("taskLevel").toString());
            item.hasSpecificTime = meta.value("timeMinute").toString() == "show";

            // KodBox timestamps are Unix seconds in UTC. Parse as UTC, then
            // convert to local for date comparison below.
            auto parseTs = [](const QJsonValue &v) {
                QString s;
                if (v.isString()) s = v.toString();
                else if (v.isDouble()) s = QString::number((qint64) v.toDouble());
                if (s.isEmpty()) return QDateTime();
                bool ok = false;
                qint64 n = s.toLongLong(&ok);
                if (!ok || n <= 0) return QDateTime();
                return QDateTime::fromSecsSinceEpoch(n, Qt::UTC).toLocalTime();
            };
            item.startTime = parseTs(meta.value("timeFrom"));
            item.endTime = parseTs(meta.value("timeTo"));

            if (!item.startTime.isValid() && !item.endTime.isValid()) {
                continue;
            }

            // Compare by local calendar date. A missing bound collapses the
            // range to the other bound (single-day task). Include items
            // whose range contains `date` OR whose range already ended
            // before *today* — "overdue" is defined relative to the real
            // current date, not the viewed date, so looking at tomorrow
            // doesn't mark today's still-running tasks as overdue.
            const QDate today = QDate::currentDate();
            QDate startDate = item.startTime.isValid() ? item.startTime.date() : QDate();
            QDate endDate   = item.endTime.isValid()   ? item.endTime.date()   : QDate();
            if (!startDate.isValid()) startDate = endDate;
            if (!endDate.isValid())   endDate   = startDate;
            const bool inRange = (date >= startDate && date <= endDate);
            const bool overdue = endDate.isValid() && endDate < today;
            if (!inRange && !overdue) continue;
            result.push_back(item);
        }

        std::sort(result.begin(), result.end(), [](const TodoItem &a, const TodoItem &b) {
            if (a.priority != b.priority) return a.priority < b.priority;
            const QDateTime &as = a.startTime.isValid() ? a.startTime : a.endTime;
            const QDateTime &bs = b.startTime.isValid() ? b.startTime : b.endTime;
            return as < bs;
        });

        cb(result, {});
    });
}

void KodBoxBackend::fetchTodosForDate(const QDate &date, FetchCallback cb) {
    if (!loggedIn_) {
        login([this, date, cb](bool ok, const QString &err) {
            if (!ok) { cb({}, err); return; }
            fetchTaskList(date, cb);
        });
    } else {
        fetchTaskList(date, [this, date, cb](const QList<TodoItem> &items, const QString &err) {
            if (!err.isEmpty()) {
                // Session may have expired; retry once after relogin.
                loggedIn_ = false;
                login([this, date, cb](bool ok, const QString &e) {
                    if (!ok) { cb({}, e); return; }
                    fetchTaskList(date, cb);
                });
                return;
            }
            cb(items, {});
        });
    }
}

void KodBoxBackend::setTaskDone(const QString &id, bool done, SetDoneCallback cb) {
    if (!loggedIn_) {
        login([this, id, done, cb](bool ok, const QString &err) {
            if (!ok) { cb(false, err); return; }
            taskEdit(id, done, cb);
        });
        return;
    }
    taskEdit(id, done, cb);
}

void KodBoxBackend::taskEdit(const QString &id, bool done, SetDoneCallback cb) {
    if (!rawTasksById_.contains(id)) {
        cb(false, QStringLiteral("任务未缓存，请先刷新"));
        return;
    }
    QJsonObject raw = rawTasksById_.value(id);

    // Merge new taskCheck / taskFinishTime into the existing metaInfo so we
    // don't clobber timeFrom/timeTo/taskLevel/etc.
    QJsonObject meta;
    const auto metaVal = raw.value("metaInfo");
    if (metaVal.isObject()) meta = metaVal.toObject();

    meta["taskCheck"] = done ? QStringLiteral("1") : QStringLiteral("0");
    if (done) {
        meta["taskFinishTime"] = QString::number(QDateTime::currentSecsSinceEpoch());
    } else {
        meta.remove("taskFinishTime");
    }

    // Same URL shape as the successful taskListSelf call: just /index.php,
    // with the routing in the POST body via API_ROUTE.
    QUrl url(baseUrl_ + "/index.php");
    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::ContentTypeHeader,
                  "application/x-www-form-urlencoded; charset=UTF-8");
    req.setHeader(QNetworkRequest::UserAgentHeader, kUserAgent);
    req.setRawHeader("X-Requested-With", "XMLHttpRequest");
    req.setRawHeader("Accept", "application/json, text/javascript, */*; q=0.01");
    req.setRawHeader("Origin", baseUrl_.toUtf8());
    req.setRawHeader("Referer", (baseUrl_ + "/").toUtf8());

    const QString metaJson =
        QString::fromUtf8(QJsonDocument(meta).toJson(QJsonDocument::Compact));

    QUrlQuery form;
    form.addQueryItem("API_ROUTE", "plugin/project/taskEdit");
    form.addQueryItem("taskID", id);
    form.addQueryItem("name", raw.value("name").toString());
    form.addQueryItem("desc", raw.value("desc").toString());
    form.addQueryItem("meta", metaJson);
    const QString csrf = csrfTokenFromCookies();
    if (!csrf.isEmpty()) form.addQueryItem("CSRF_TOKEN", csrf);

    const QByteArray body = form.toString(QUrl::FullyEncoded).toUtf8();

    QNetworkReply *reply = nam_.post(req, body);
    connect(reply, &QNetworkReply::finished, this,
            [this, id, done, meta, cb, reply]() {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            cb(false, reply->errorString());
            return;
        }
        const QByteArray bytes = reply->readAll();
        const auto doc = QJsonDocument::fromJson(bytes);
        if (!doc.isObject()) {
            cb(false, QStringLiteral("taskEdit: 响应不是 JSON (%1)")
                          .arg(QString::fromUtf8(bytes).left(200)));
            return;
        }
        const auto obj = doc.object();
        if (!obj.value("code").toBool()) {
            const QString dataStr = obj.contains("data")
                ? QString::fromUtf8(QJsonDocument(obj.value("data").toObject())
                                        .toJson(QJsonDocument::Compact))
                : QString();
            cb(false, QStringLiteral("taskEdit 失败: ") +
                      (dataStr.isEmpty() ? QString::fromUtf8(bytes).left(200)
                                         : dataStr));
            return;
        }
        // Update local cache so the next toggle uses the new state.
        if (rawTasksById_.contains(id)) {
            QJsonObject cached = rawTasksById_.value(id);
            cached["metaInfo"] = meta;
            rawTasksById_.insert(id, cached);
        }
        cb(true, {});
    });
}
