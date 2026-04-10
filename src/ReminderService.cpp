#include "ReminderService.h"

#include <QDateTime>
#include <QDesktopServices>
#include <QTimer>
#include <QUrl>

#include "ITodoBackend.h"
#include "LocalTodoStore.h"
#include "ReminderStore.h"
#include "ReminderToast.h"

ReminderService::ReminderService(QObject *parent) : QObject(parent) {
    lastNotifiedDate_ = QDate::currentDate();
    notifiedIds_ = ReminderStore::loadForDate(lastNotifiedDate_);

    timer_ = new QTimer(this);
    timer_->setInterval(30 * 1000);
    connect(timer_, &QTimer::timeout, this, &ReminderService::check);
    timer_->start();
}

void ReminderService::updateCandidates(const QList<TodoItem> &remoteItems,
                                       const QList<TodoItem> &localItems) {
    candidates_ = remoteItems;
    for (const auto &t : localItems) {
        if (t.hasSpecificTime) candidates_.append(t);
    }
    // Run a check immediately so new items that are already due fire.
    check();
}

void ReminderService::check() {
    const QDate today = QDate::currentDate();
    if (today != lastNotifiedDate_) {
        notifiedIds_ = ReminderStore::loadForDate(today);
        snoozedUntil_.clear();
        lastNotifiedDate_ = today;
    }

    const QDateTime now = QDateTime::currentDateTime();
    bool changed = false;

    for (const auto &t : candidates_) {
        if (t.done) continue;
        if (!t.hasSpecificTime) continue;
        if (!t.startTime.isValid()) continue;

        // Honor an active snooze.
        const auto snIt = snoozedUntil_.constFind(t.id);
        if (snIt != snoozedUntil_.constEnd()) {
            if (now < snIt.value()) continue;
            snoozedUntil_.remove(t.id);
        }

        if (notifiedIds_.contains(t.id)) continue;

        const qint64 msPast = t.startTime.msecsTo(now);
        if (msPast < 0) continue;
        if (msPast > 5 * 60 * 1000) {
            notifiedIds_.insert(t.id);
            changed = true;
            continue;
        }

        showToast(t);
        notifiedIds_.insert(t.id);
        changed = true;
    }

    if (changed) ReminderStore::saveForDate(today, notifiedIds_);
}

void ReminderService::showToast(const TodoItem &t) {
    const QString taskId = t.id;
    const QString projectId = t.projectId;
    const bool isLocal = t.local;
    const QString base = baseUrl_;

    auto *toast = new ReminderToast(t);

    connect(toast, &ReminderToast::markDoneRequested, this,
            [this, taskId, isLocal]() {
        if (isLocal) {
            LocalTodoStore::setDone(taskId, true);
            emit statusMessage(QStringLiteral("已标记为完成"));
            emit taskMarkedDone(taskId, true);
            return;
        }
        if (!backend_) return;
        backend_->setTaskDone(taskId, true,
            [this, taskId](bool ok, const QString &err) {
                if (!ok) {
                    emit statusMessage(QStringLiteral("更新失败: ") + err);
                } else {
                    emit statusMessage(QStringLiteral("已标记为完成"));
                    emit taskMarkedDone(taskId, false);
                }
            });
    });

    connect(toast, &ReminderToast::snoozeRequested, this,
            [this, taskId]() {
        snoozedUntil_[taskId] =
            QDateTime::currentDateTime().addSecs(10 * 60);
        notifiedIds_.remove(taskId);
        ReminderStore::saveForDate(QDate::currentDate(), notifiedIds_);
    });

    connect(toast, &ReminderToast::openRequested, this,
            [this, base, projectId, taskId, isLocal]() {
        if (isLocal) {
            emit statusMessage(QStringLiteral("本地待办"));
            return;
        }
        QString url = base;
        while (url.endsWith(QLatin1Char('/'))) url.chop(1);
        if (!projectId.isEmpty() && !taskId.isEmpty()) {
            url += QStringLiteral("/#project/%1&id=%2")
                       .arg(projectId, taskId);
        }
        QDesktopServices::openUrl(QUrl(url));
    });

    toast->popup();
}
