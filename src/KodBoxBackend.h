#ifndef MTODO_KODBOXBACKEND_H
#define MTODO_KODBOXBACKEND_H

#include "ITodoBackend.h"
#include <QNetworkAccessManager>
#include <QString>
#include <QHash>
#include <QJsonObject>

class KodBoxBackend : public ITodoBackend {
    Q_OBJECT
public:
    KodBoxBackend(QString baseUrl, QString username, QString password, QObject *parent = nullptr);

    void fetchTodosForDate(const QDate &date, FetchCallback cb) override;
    void setTaskDone(const QString &id, bool done, SetDoneCallback cb) override;

private:
    void login(std::function<void(bool ok, const QString &error)> done);
    void fetchTaskList(const QDate &date, FetchCallback cb);
    void taskEdit(const QString &id, bool done, SetDoneCallback cb);
    QString csrfTokenFromCookies() const;

    QString baseUrl_;
    QString username_;
    QString password_;
    QString accessToken_;
    QNetworkAccessManager nam_;
    bool loggedIn_ = false;

    // Cache of the raw task JSON keyed by taskID, populated on fetch. Used
    // by setTaskDone to merge new flags into the existing metaInfo without
    // clobbering time/priority/etc.
    QHash<QString, QJsonObject> rawTasksById_;
};

#endif
