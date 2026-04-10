#ifndef MTODO_QUICKADDSERVICE_H
#define MTODO_QUICKADDSERVICE_H

#include <QDate>
#include <QObject>
#include <QString>

class DeepSeekClient;

// Encapsulates the quick-add pipeline: local parse → optional DeepSeek
// fallback → store to LocalTodoStore. The host (TodoWidget) feeds it raw
// text and reacts to signals — it never touches the parser or the AI
// client directly.
class QuickAddService : public QObject {
    Q_OBJECT
public:
    explicit QuickAddService(QObject *parent = nullptr);

    void setDeepSeekKey(const QString &key);
    bool hasAi() const;

    // Parse locally and store immediately.
    void addLocal(const QString &text, const QDate &defaultDate);

    // Parse via DeepSeek; on failure, falls back to the local parser.
    void addWithAi(const QString &text, const QDate &defaultDate);

signals:
    // Emitted after a todo is successfully stored. `summary` is a
    // human-readable one-liner like "已添加: 明天 09:00" for the status bar.
    void added(const QString &summary);
    // AI request started / finished — host should disable / re-enable input.
    void aiStarted();
    void aiFinished();

private:
    static QString makeSummary(const QDate &date, const QTime &time,
                               bool hasTime);

    DeepSeekClient *deepseek_ = nullptr;
};

#endif
