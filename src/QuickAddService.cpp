#include "QuickAddService.h"

#include <QDate>
#include <QTime>

#include "DeepSeekClient.h"
#include "LocalTodoStore.h"
#include "QuickAddParser.h"

QuickAddService::QuickAddService(QObject *parent) : QObject(parent) {
    deepseek_ = new DeepSeekClient(this);
}

void QuickAddService::setDeepSeekKey(const QString &key) {
    deepseek_->setApiKey(key);
}

bool QuickAddService::hasAi() const {
    return deepseek_ && deepseek_->hasKey();
}

QString QuickAddService::makeSummary(const QDate &date, const QTime &time,
                                     bool hasTime) {
    const QDate today = QDate::currentDate();
    const qint64 diff = today.daysTo(date);
    QString when;
    if (diff == 0)       when = QStringLiteral("今天");
    else if (diff == 1)  when = QStringLiteral("明天");
    else if (diff == -1) when = QStringLiteral("昨天");
    else                 when = date.toString("MM/dd");
    if (hasTime) when += " " + time.toString("HH:mm");
    return QStringLiteral("已添加: ") + when;
}

void QuickAddService::addLocal(const QString &text, const QDate &defaultDate) {
    Q_UNUSED(defaultDate);
    const auto p = QuickAddParser::parse(text);
    LocalTodoStore::add(p.title.isEmpty() ? text : p.title,
                        p.date,
                        p.hasSpecificTime ? p.time : QTime());

    if (p.hasSpecificTime) {
        emit added(makeSummary(p.date, p.time, true));
    } else if (p.date != QDate::currentDate()) {
        emit added(QStringLiteral("已添加到 ") + p.date.toString("MM/dd"));
    } else {
        emit added(QString());
    }
}

void QuickAddService::addWithAi(const QString &text, const QDate &defaultDate) {
    Q_UNUSED(defaultDate);
    if (!hasAi()) {
        addLocal(text, defaultDate);
        return;
    }

    emit aiStarted();

    const QString original = text;
    deepseek_->parseTodo(text, QDate::currentDate(),
        [this, original](const DeepSeekClient::Result &r) {
            emit aiFinished();
            if (!r.ok) {
                // Fall back to the local parser so date/time keywords the
                // offline parser CAN understand are still honored.
                const auto local = QuickAddParser::parse(original);
                LocalTodoStore::add(
                    local.title.isEmpty() ? original : local.title,
                    local.date,
                    local.hasSpecificTime ? local.time : QTime());
                emit added(QStringLiteral("AI 解析失败（已用本地解析）: ") +
                           r.error);
                return;
            }

            LocalTodoStore::add(r.title, r.date,
                                r.hasSpecificTime ? r.time : QTime());
            emit added(QStringLiteral("AI ") +
                       makeSummary(r.date, r.time, r.hasSpecificTime));
        });
}
