#ifndef MTODO_QUICKADDPARSER_H
#define MTODO_QUICKADDPARSER_H

#include <QDate>
#include <QString>
#include <QTime>

// Naive Chinese natural-language parser for the local quick-add input.
// Pulls a target date and optional specific time out of the raw string,
// leaving the remainder as the todo title. Only bare HH:MM clocks work
// regardless of language; all date and time-of-day keywords are
// currently Chinese only.
//
// Examples (all return hasSpecificTime=true unless noted):
//   "10:30 开会"              → today 10:30, title "开会"
//   "明天 9:00 周报"          → tomorrow 09:00, title "周报"
//   "今晚 买电池"              → today 19:00, title "买电池"
//   "明早 跑步"                → tomorrow 07:00, title "跑步"
//   "后天 15:45 交报告"       → today+2 15:45, title "交报告"
//   "下午3点开会"              → today 15:00, title "开会"
//   "今晚8点"                  → today 20:00, title "今晚8点"
//   "买牛奶"                   → today, no time, title "买牛奶"
//
// The parser is deliberately small and deterministic — edge cases that
// it can't classify simply fall through as "title only, today, no time".
// DeepSeekClient wraps an LLM on top as an optional fallback.
namespace QuickAddParser {

struct Parsed {
    QString title;
    QDate date;
    QTime time;
    bool hasSpecificTime = false;
};

Parsed parse(const QString &text);

} // namespace QuickAddParser

#endif
