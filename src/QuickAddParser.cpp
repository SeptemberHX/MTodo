// See QuickAddParser.h for the supported surface — Chinese date/time
// keywords plus bare HH:MM clocks. English relative-day words are not
// handled; an LLM fallback (DeepSeekClient) covers them when enabled.

#include "QuickAddParser.h"

#include <QRegularExpression>
#include <QString>

namespace QuickAddParser {

namespace {

// Tracks whether a named time-of-day hinted at AM or PM so a later
// numeric clock ("3点", "8:00") can be shifted into the right half.
enum DayHalf { HalfNone, HalfAm, HalfPm };

// Remove every occurrence of `needle` from `haystack`.
void stripAll(QString &haystack, const QString &needle) {
    if (needle.isEmpty()) return;
    haystack.remove(needle);
}

// Try to match + apply a relative-day keyword. Returns true if found.
bool applyDayKeyword(QString &text, QDate &date) {
    struct Key { const char *zh; int offset; };
    // Longer keywords come first so "大后天" isn't eaten by "后天".
    static const Key keys[] = {
        {"大后天", 3},
        {"大前天", -3},
        {"后天", 2},
        {"前天", -2},
        {"明天", 1}, {"明日", 1},
        {"今天", 0}, {"今日", 0},
        {"昨天", -1}, {"昨日", -1},
    };
    for (const auto &k : keys) {
        const QString key = QString::fromUtf8(k.zh);
        if (text.contains(key)) {
            date = QDate::currentDate().addDays(k.offset);
            stripAll(text, key);
            return true;
        }
    }
    return false;
}

// Try to match + apply a named time-of-day (早上 / 今晚 / 傍晚 / ...).
// Also emits an AM/PM hint so a subsequent numeric clock can be shifted
// into the right half of the day. Some keywords also imply tomorrow
// (明早, 明晚).
struct NamedTime {
    const char *zh;
    int hour;
    int minute;
    int dayOffset;
    DayHalf half;
};

bool applyNamedTime(QString &text, QDate &date, QTime &time,
                    bool &hasTime, DayHalf &half) {
    static const NamedTime words[] = {
        // Tomorrow-shifted first so 明早/明晚 win over bare 早上/晚上.
        {"明早",      7,  0, 1, HalfAm},
        {"明晨",      7,  0, 1, HalfAm},
        {"明晚",     19,  0, 1, HalfPm},
        {"明天早上",  7,  0, 1, HalfAm},
        {"明天上午",  9,  0, 1, HalfAm},
        {"明天下午", 14,  0, 1, HalfPm},
        {"明天晚上", 19,  0, 1, HalfPm},

        {"今早",      7,  0, 0, HalfAm},
        {"今晨",      7,  0, 0, HalfAm},
        {"今晚",     19,  0, 0, HalfPm},

        {"清晨",      6, 30, 0, HalfAm},
        {"早晨",      7,  0, 0, HalfAm},
        {"早上",      8,  0, 0, HalfAm},
        {"上午",      9,  0, 0, HalfAm},
        {"中午",     12,  0, 0, HalfNone},
        {"午后",     14,  0, 0, HalfPm},
        {"下午",     14,  0, 0, HalfPm},
        {"傍晚",     18,  0, 0, HalfPm},
        {"晚上",     19,  0, 0, HalfPm},
        {"深夜",     23,  0, 0, HalfPm},
    };
    for (const auto &w : words) {
        const QString key = QString::fromUtf8(w.zh);
        if (text.contains(key)) {
            time = QTime(w.hour, w.minute);
            hasTime = true;
            half = w.half;
            if (w.dayOffset != 0) {
                date = QDate::currentDate().addDays(w.dayOffset);
            }
            stripAll(text, key);
            return true;
        }
    }
    return false;
}

// Apply an explicit clock: HH:MM / HH：MM (full-width colon) / H点 / H点M分.
// Updates `time` and `hasTime` when a match is found, and removes the
// matched characters from `text`. `half` gives an AM/PM hint from an
// earlier time-of-day keyword (下午, 晚上, ...) so "下午3点" → 15:00.
bool applyClock(QString &text, QTime &time, bool &hasTime, DayHalf half) {
    auto adjustForHalf = [half](int h) {
        if (half == HalfPm && h < 12) return h + 12;
        return h;
    };

    // 24-hour HH:MM (half or full-width colon).
    static const QRegularExpression rxColon(QStringLiteral(
        R"((\d{1,2})\s*[:：]\s*(\d{1,2}))"));
    auto m = rxColon.match(text);
    if (m.hasMatch()) {
        int h  = m.captured(1).toInt();
        const int mm = m.captured(2).toInt();
        if (h >= 0 && h < 24 && mm >= 0 && mm < 60) {
            h = adjustForHalf(h);
            if (h < 24) {
                time = QTime(h, mm);
                hasTime = true;
                text.remove(m.capturedStart(), m.capturedLength());
                return true;
            }
        }
    }

    // Chinese "N点" or "N点M分".
    static const QRegularExpression rxDian(QStringLiteral(
        R"((\d{1,2})\s*点\s*(\d{1,2})?\s*分?)"));
    auto m2 = rxDian.match(text);
    if (m2.hasMatch()) {
        int h  = m2.captured(1).toInt();
        const int mm = m2.captured(2).isEmpty() ? 0 : m2.captured(2).toInt();
        if (h >= 0 && h < 24 && mm >= 0 && mm < 60) {
            h = adjustForHalf(h);
            if (h < 24) {
                time = QTime(h, mm);
                hasTime = true;
                text.remove(m2.capturedStart(), m2.capturedLength());
                return true;
            }
        }
    }
    return false;
}

QString collapseWhitespace(QString s) {
    static const QRegularExpression rxWs(QStringLiteral(R"(\s+)"));
    s.replace(rxWs, QStringLiteral(" "));
    return s.trimmed();
}

} // anonymous namespace

Parsed parse(const QString &text) {
    Parsed out;
    out.date = QDate::currentDate();

    QString remaining = text.trimmed();
    if (remaining.isEmpty()) return out;

    // Order matters: named time (明早/明晚) may override the day, so try
    // it FIRST. Then fall through to explicit relative-day words. The
    // named-time pass also leaves an AM/PM hint that applyClock consumes
    // so "下午3点" lands at 15:00 instead of 03:00.
    DayHalf half = HalfNone;
    applyNamedTime(remaining, out.date, out.time, out.hasSpecificTime, half);
    applyDayKeyword(remaining, out.date);
    applyClock(remaining, out.time, out.hasSpecificTime, half);

    out.title = collapseWhitespace(remaining);
    if (out.title.isEmpty()) {
        // Pure time-only input — fall back to the full original string
        // so we never silently lose the user's input.
        out.title = text.trimmed();
    }
    return out;
}

} // namespace QuickAddParser
