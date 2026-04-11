#include "TodoRowWidget.h"

#include <QCheckBox>
#include <QFont>
#include <QFontMetrics>
#include <QHBoxLayout>
#include <QPainter>
#include <QSignalBlocker>
#include <QToolButton>
#include <QVBoxLayout>

// ---------- ElideLabel ----------

void ElideLabel::setFullText(const QString &t) {
    fullText_ = t;
    updateElided();
}

QSize ElideLabel::sizeHint() const {
    return QSize(0, QLabel::sizeHint().height());
}

QSize ElideLabel::minimumSizeHint() const {
    return QSize(0, QLabel::minimumSizeHint().height());
}

void ElideLabel::resizeEvent(QResizeEvent *e) {
    QLabel::resizeEvent(e);
    updateElided();
}

void ElideLabel::updateElided() {
    if (fullText_.isEmpty()) { setText(QString()); return; }
    const QFontMetrics fm(font());
    setText(fm.elidedText(fullText_, Qt::ElideRight, qMax(0, width() - 2)));
}

// ---------- CountBadge ----------

CountBadge::CountBadge(QWidget *parent) : QWidget(parent) {
    setFixedSize(24, 18);
    setAttribute(Qt::WA_TranslucentBackground);
}

void CountBadge::setState(int count, const QColor &color) {
    count_ = count;
    color_ = color;
    update();
}

void CountBadge::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(color_);
    const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    p.drawRoundedRect(r, r.height() / 2.0, r.height() / 2.0);
    QFont f = font();
    f.setBold(true);
    f.setPointSizeF(f.pointSizeF() - 1.0);
    p.setFont(f);
    p.setPen(QColor(255, 255, 255, 245));
    p.drawText(rect(), Qt::AlignCenter, QString::number(count_));
}

// ---------- free helpers ----------

QColor priorityColorFor(int priority, bool dark) {
    if (dark) {
        switch (priority) {
            case 1:  return QColor(255, 106,  94);
            case 2:  return QColor(255, 170,  80);
            case 8:  return QColor(168, 186, 206);
            case 9:  return QColor(128, 145, 163);
            default: return QColor(240, 244, 250);
        }
    }
    // Light mode: dark text, accent colors slightly deeper for contrast.
    switch (priority) {
        case 1:  return QColor(210,  50,  40);
        case 2:  return QColor(200, 120,  20);
        case 8:  return QColor(110, 130, 155);
        case 9:  return QColor(140, 155, 175);
        default: return QColor( 25,  30,  42);
    }
}

QString formatTimePart(const TodoItem &t) {
    const QDate today = QDate::currentDate();
    const QDate startD = t.startTime.isValid() ? t.startTime.date() : QDate();
    const QDate endD   = t.endTime.isValid()   ? t.endTime.date()   : QDate();

    // Multi-day task: show full start–end range.
    if (startD.isValid() && endD.isValid() && startD != endD) {
        if (t.hasSpecificTime) {
            return t.startTime.toString("MM/dd HH:mm") +
                   QStringLiteral(" - ") +
                   t.endTime.toString("MM/dd HH:mm");
        }
        return startD.toString("MM/dd") +
               QStringLiteral(" - ") +
               endD.toString("MM/dd");
    }

    // Single-day task: prefix date if not today.
    const QDate itemDate = startD.isValid() ? startD : endD;
    const bool showDate = itemDate.isValid() && itemDate != today;

    if (t.startTime.isValid() && t.hasSpecificTime) {
        QString s = showDate ? t.startTime.toString("MM/dd HH:mm")
                             : t.startTime.toString("HH:mm");
        if (t.endTime.isValid() && t.endTime != t.startTime)
            s += "-" + t.endTime.toString("HH:mm");
        return s;
    }
    if (showDate) return itemDate.toString("MM/dd");
    return QStringLiteral("全天");
}

// ---------- makeTodoRow ----------

TodoRow *makeTodoRow(const TodoItem &t, bool dark,
                     std::function<void()> onDelete) {
    auto *row = new TodoRow;
    row->setAttribute(Qt::WA_TranslucentBackground);
    row->setObjectName("TodoRow");

    auto *h = new QHBoxLayout(row);
    h->setContentsMargins(4, t.local ? 2 : 4, 10, t.local ? 2 : 4);
    h->setSpacing(7);

    auto *cb = new QCheckBox();
    cb->setObjectName(QStringLiteral("TodoRowCheck"));
    cb->setFocusPolicy(Qt::NoFocus);
    cb->setCursor(Qt::PointingHandCursor);
    cb->setFixedSize(16, 16);
    cb->setContentsMargins(0, 0, 0, 0);

    {
        const QColor tc = priorityColorFor(t.priority, dark);
        const QString col = QString("rgb(%1,%2,%3)")
                                .arg(tc.red()).arg(tc.green()).arg(tc.blue());
        cb->setStyleSheet(QString(
            "QCheckBox { background: transparent; spacing: 0; padding: 0; margin: 0; }"
            "QCheckBox::indicator {"
            "  width: 13px; height: 13px;"
            "  border: 1px solid %1;"
            "  border-radius: 3px;"
            "  background-color: transparent;"
            "}"
            "QCheckBox::indicator:hover {"
            "  border: 1px solid %1;"
            "  background-color: rgba(%2,%3,%4,50);"
            "}"
            "QCheckBox::indicator:checked {"
            "  border: 1px solid %1;"
            "  background-color: %1;"
            "}"
        ).arg(col).arg(tc.red()).arg(tc.green()).arg(tc.blue()));
    }

    h->addWidget(cb, 0,
                 (t.local ? Qt::AlignVCenter : Qt::AlignTop) | Qt::AlignHCenter);

    auto *col = new QVBoxLayout;
    col->setContentsMargins(0, 0, 0, 0);
    col->setSpacing(1);

    auto *title = new ElideLabel();
    title->setObjectName(QStringLiteral("TodoRowTitle"));
    title->setAttribute(Qt::WA_TranslucentBackground);
    title->setTextInteractionFlags(Qt::NoTextInteraction);
    title->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    title->setMinimumWidth(0);
    {
        QFont tf = title->font();
        tf.setPointSizeF(tf.pointSizeF() + 0.5);
        if (t.done) tf.setStrikeOut(true);
        title->setFont(tf);
    }
    QColor tc = t.done ? (dark ? QColor(140, 152, 168) : QColor(160, 170, 185))
                       : priorityColorFor(t.priority, dark);
    const int titleAlpha = t.done ? 170 : 240;
    title->setStyleSheet(QString("color: rgba(%1,%2,%3,%4); background: transparent;")
                             .arg(tc.red()).arg(tc.green()).arg(tc.blue()).arg(titleAlpha));
    title->setFullText(t.name);

    col->addWidget(title);
    // Overdue = the task's END (deadline) has passed. Multi-day tasks
    // spanning into today are still active, not overdue.
    const QDate overdueDate = t.endTime.isValid() ? t.endTime.date()
                            : (t.startTime.isValid() ? t.startTime.date()
                                                     : QDate());
    const bool isOverdue = !t.done && overdueDate.isValid()
                           && overdueDate < QDate::currentDate();
    // Show meta for: remote items (always), timed locals, or overdue items.
    const bool showMeta = !t.local || t.hasSpecificTime || isOverdue;
    if (showMeta) {
        auto *meta = new ElideLabel();
        meta->setAttribute(Qt::WA_TranslucentBackground);
        QString metaText = formatTimePart(t);
        if (isOverdue) {
            metaText = QStringLiteral("逾期  ·  ") + metaText;
        } else if (!t.local && !t.projectName.isEmpty()) {
            metaText += "  ·  " + t.projectName;
        }
        meta->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        meta->setMinimumWidth(0);
        QString metaColor;
        if (isOverdue) {
            // Red + bold for overdue emphasis — applies to both remote and local.
            metaColor = dark ? "rgba(255,118,100,220)" : "rgba(210,50,40,210)";
            QFont mf = meta->font();
            mf.setBold(true);
            meta->setFont(mf);
        } else {
            metaColor = dark
                ? QString("rgba(200,212,228,%1)").arg(t.done ? 110 : 160)
                : QString("rgba(60,75,95,%1)").arg(t.done ? 100 : 170);
        }
        meta->setStyleSheet(QString(
            "color: %1; font-size: 11px; background: transparent;")
            .arg(metaColor));
        meta->setFullText(metaText);
        col->addWidget(meta);
    }
    h->addLayout(col, 1);

    if (onDelete) {
        auto *del = new QToolButton();
        del->setText(QStringLiteral("×"));
        del->setFocusPolicy(Qt::NoFocus);
        del->setCursor(Qt::PointingHandCursor);
        del->setFixedSize(16, 16);
        del->setStyleSheet(QString(
            "QToolButton {"
            "  color: %1;"
            "  background: transparent;"
            "  border: none;"
            "  font-size: 15px;"
            "  font-weight: bold;"
            "  padding: 0;"
            "  margin: 0;"
            "}"
            "QToolButton:hover { color: rgba(255,110,100,235); }")
            .arg(dark ? "rgba(200,210,225,140)" : "rgba(80,90,105,140)"));
        QObject::connect(del, &QToolButton::clicked, row,
                         [fn = std::move(onDelete)]() { fn(); });
        h->addWidget(del, 0, Qt::AlignVCenter);
    }

    QObject::connect(cb, &QCheckBox::toggled, title, [title](bool on) {
        QFont f = title->font();
        f.setStrikeOut(on);
        title->setFont(f);
    });

    if (t.done) {
        QSignalBlocker blocker(cb);
        cb->setChecked(true);
    }

    return row;
}
