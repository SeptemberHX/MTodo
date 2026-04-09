#ifndef MTODO_DEEPSEEKCLIENT_H
#define MTODO_DEEPSEEKCLIENT_H

#include <QObject>
#include <QDate>
#include <QTime>
#include <QString>
#include <QNetworkAccessManager>
#include <functional>

// Minimal DeepSeek chat-completion client used only to parse the user's
// quick-add text into {date, time, title}. One request per button press;
// no streaming, no history. If parsing fails for any reason (network,
// HTTP, invalid JSON, missing fields) the callback reports ok=false with
// an error message and the caller falls back to the local parser result.
class DeepSeekClient : public QObject {
    Q_OBJECT
public:
    struct Result {
        bool ok = false;
        QString error;
        QString title;
        QDate date;
        QTime time;
        bool hasSpecificTime = false;
    };

    using Callback = std::function<void(const Result &)>;

    explicit DeepSeekClient(QObject *parent = nullptr);

    void setApiKey(const QString &key) { apiKey_ = key; }
    bool hasKey() const { return !apiKey_.isEmpty(); }

    // Ask DeepSeek to parse `text`, using `today` as the reference date
    // for relative terms like "明天". `cb` is invoked once with either
    // ok=true + filled fields or ok=false + error string.
    void parseTodo(const QString &text, const QDate &today, Callback cb);

private:
    QString apiKey_;
    QNetworkAccessManager nam_;
};

#endif
