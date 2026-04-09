#include "DeepSeekClient.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPointer>
#include <QRegularExpression>
#include <QTimer>
#include <QUrl>

DeepSeekClient::DeepSeekClient(QObject *parent) : QObject(parent) {}

static QString buildSystemPrompt(const QDate &today) {
    return QStringLiteral(
        "You are a Chinese/English natural-language todo parser. "
        "Given a short phrase describing a task, extract three fields and "
        "return them as a single JSON object with NO markdown fences and "
        "NO commentary:\n"
        "{\n"
        "  \"title\": \"<the task itself, stripped of date/time words>\",\n"
        "  \"date\":  \"YYYY-MM-DD\",\n"
        "  \"time\":  \"HH:MM\" or null\n"
        "}\n"
        "Today is %1. If the phrase doesn't specify a date, use today. "
        "If the phrase doesn't specify a time, set time to null. "
        "Use 24-hour time. Respond with JSON only."
    ).arg(today.toString(Qt::ISODate));
}

// Extract the first {...} block from a blob of text. DeepSeek usually
// returns bare JSON but sometimes wraps it in ```json fences.
static QByteArray extractJsonBlob(const QByteArray &raw) {
    QString s = QString::fromUtf8(raw).trimmed();
    // Drop any leading/trailing ``` fences.
    static const QRegularExpression rxFence(
        QStringLiteral(R"(^```(?:json)?\s*|\s*```$)"),
        QRegularExpression::MultilineOption);
    s.remove(rxFence);
    const int open = s.indexOf(QLatin1Char('{'));
    const int close = s.lastIndexOf(QLatin1Char('}'));
    if (open < 0 || close <= open) return {};
    return s.mid(open, close - open + 1).toUtf8();
}

void DeepSeekClient::parseTodo(const QString &text, const QDate &today,
                               Callback cb) {
    if (apiKey_.isEmpty()) {
        Result r;
        r.ok = false;
        r.error = QStringLiteral("未配置 DeepSeek API Key");
        cb(r);
        return;
    }

    QJsonObject system{
        {"role", "system"},
        {"content", buildSystemPrompt(today)}
    };
    QJsonObject user{
        {"role", "user"},
        {"content", text}
    };
    QJsonArray messages;
    messages.append(system);
    messages.append(user);

    QJsonObject body{
        {"model", "deepseek-chat"},
        {"messages", messages},
        {"temperature", 0.0},
        {"stream", false}
    };

    QNetworkRequest req(QUrl("https://api.deepseek.com/v1/chat/completions"));
    req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    req.setRawHeader("Authorization",
                     ("Bearer " + apiKey_.toUtf8()));
    req.setRawHeader("Accept", "application/json");
    // Transfer-level timeout (Qt 5.15+): abort the reply if no bytes
    // move for 15 s. This is the primary defence against a stuck
    // request keeping the quick-add row disabled forever.
    req.setTransferTimeout(15000);

    QNetworkReply *reply = nam_.post(
        req, QJsonDocument(body).toJson(QJsonDocument::Compact));

    // Belt-and-suspenders watchdog: some TLS stalls don't surface via
    // transferTimeout, so we also install a single-shot timer that
    // aborts the reply after 20 s regardless of the transport state.
    auto *watchdog = new QTimer(this);
    watchdog->setSingleShot(true);
    watchdog->setInterval(20000);
    QPointer<QNetworkReply> replyPtr(reply);
    connect(watchdog, &QTimer::timeout, this, [replyPtr]() {
        if (replyPtr && replyPtr->isRunning()) {
            replyPtr->abort();
        }
    });
    watchdog->start();

    connect(reply, &QNetworkReply::finished, this,
            [this, reply, cb, watchdog]() {
        watchdog->stop();
        watchdog->deleteLater();
        reply->deleteLater();
        Result r;

        if (reply->error() != QNetworkReply::NoError) {
            r.ok = false;
            if (reply->error() == QNetworkReply::OperationCanceledError) {
                r.error = QStringLiteral("请求超时");
            } else {
                r.error = reply->errorString();
            }
            cb(r);
            return;
        }

        const QByteArray body = reply->readAll();
        const auto doc = QJsonDocument::fromJson(body);
        if (!doc.isObject()) {
            r.ok = false;
            r.error = QStringLiteral("响应不是 JSON");
            cb(r);
            return;
        }
        const auto root = doc.object();
        const auto choices = root.value("choices").toArray();
        if (choices.isEmpty()) {
            r.ok = false;
            r.error = QStringLiteral("DeepSeek 返回为空: ") +
                      QString::fromUtf8(body).left(200);
            cb(r);
            return;
        }
        const QString content = choices.at(0).toObject()
                                    .value("message").toObject()
                                    .value("content").toString();
        const QByteArray blob = extractJsonBlob(content.toUtf8());
        const auto parsedDoc = QJsonDocument::fromJson(blob);
        if (!parsedDoc.isObject()) {
            r.ok = false;
            r.error = QStringLiteral("无法解析 LLM 输出: ") +
                      content.left(200);
            cb(r);
            return;
        }
        const auto o = parsedDoc.object();
        r.title = o.value("title").toString().trimmed();
        r.date = QDate::fromString(o.value("date").toString(), Qt::ISODate);
        if (!r.date.isValid()) r.date = QDate::currentDate();

        const auto tv = o.value("time");
        if (tv.isString() && !tv.toString().isEmpty()) {
            r.time = QTime::fromString(tv.toString(), "HH:mm");
            if (!r.time.isValid()) {
                r.time = QTime::fromString(tv.toString(), "H:mm");
            }
            r.hasSpecificTime = r.time.isValid();
        }

        if (r.title.isEmpty()) {
            r.ok = false;
            r.error = QStringLiteral("LLM 未返回 title 字段");
        } else {
            r.ok = true;
        }
        cb(r);
    });
}
