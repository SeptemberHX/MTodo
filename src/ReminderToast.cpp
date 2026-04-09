#include "ReminderToast.h"

#include <QApplication>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QScreen>
#include <QShowEvent>
#include <QTimer>
#include <QVBoxLayout>

#include "WindowBlurHelper.h"

#ifdef Q_OS_WIN
#  include <windows.h>
#endif

static const char *kToastQss = R"(
ReminderToast { background: transparent; }
ReminderToast QLabel { color: #E6EDF5; background: transparent; }
ReminderToast QLabel#title { font-size: 11pt; font-weight: 700; }
ReminderToast QLabel#meta  { color: #B8C6D9; font-size: 9pt; }
ReminderToast QPushButton {
    color: #E6EDF5;
    background-color: #1C2330;
    border: 1px solid #2F3945;
    border-radius: 6px;
    padding: 5px 12px;
    min-width: 64px;
}
ReminderToast QPushButton:hover {
    background-color: #242C3B;
    border: 1px solid #3A4552;
}
ReminderToast QPushButton#primary {
    background-color: #2D7FD3;
    border: 1px solid #2D7FD3;
    color: #FFFFFF;
}
ReminderToast QPushButton#primary:hover {
    background-color: #3A8CE0;
    border: 1px solid #3A8CE0;
}
)";

ReminderToast::ReminderToast(const TodoItem &item, QWidget *parent)
    : QWidget(parent), item_(item) {
    setWindowFlags(Qt::Tool | Qt::FramelessWindowHint |
                   Qt::WindowStaysOnTopHint | Qt::WindowDoesNotAcceptFocus |
                   Qt::NoDropShadowWindowHint);
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_DeleteOnClose);
    setAttribute(Qt::WA_ShowWithoutActivating);
    setFont(QApplication::font());
    setStyleSheet(QString::fromUtf8(kToastQss));
    resize(340, 120);

    dismissTimer_ = new QTimer(this);
    dismissTimer_->setSingleShot(true);
    dismissTimer_->setInterval(15000);
    connect(dismissTimer_, &QTimer::timeout, this, &QWidget::close);

    buildUi();
}

void ReminderToast::buildUi() {
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(16, 12, 16, 12);
    root->setSpacing(8);

    auto *title = new QLabel();
    title->setObjectName(QStringLiteral("title"));
    title->setText(QStringLiteral("该开始: ") + item_.name);
    title->setWordWrap(true);
    root->addWidget(title);

    auto *meta = new QLabel();
    meta->setObjectName(QStringLiteral("meta"));
    QString m;
    if (item_.hasSpecificTime && item_.startTime.isValid()) {
        m = item_.startTime.toString("HH:mm");
        if (item_.endTime.isValid() && item_.endTime != item_.startTime) {
            m += "-" + item_.endTime.toString("HH:mm");
        }
    }
    if (!item_.projectName.isEmpty()) {
        if (!m.isEmpty()) m += "  ·  ";
        m += item_.projectName;
    }
    if (!m.isEmpty()) {
        meta->setText(m);
        root->addWidget(meta);
    }

    auto *row = new QHBoxLayout();
    row->setSpacing(8);
    row->addStretch();

    auto *snoozeBtn = new QPushButton(QStringLiteral("稍后 10 分"));
    auto *openBtn   = new QPushButton(QStringLiteral("打开"));
    auto *doneBtn   = new QPushButton(QStringLiteral("完成"));
    doneBtn->setObjectName(QStringLiteral("primary"));

    for (auto *btn : {snoozeBtn, openBtn, doneBtn}) {
        btn->setCursor(Qt::PointingHandCursor);
        btn->setFocusPolicy(Qt::NoFocus);
    }

    row->addWidget(snoozeBtn);
    row->addWidget(openBtn);
    row->addWidget(doneBtn);
    root->addLayout(row);

    connect(snoozeBtn, &QPushButton::clicked, this, [this]() {
        emit snoozeRequested();
        close();
    });
    connect(openBtn, &QPushButton::clicked, this, [this]() {
        emit openRequested();
        close();
    });
    connect(doneBtn, &QPushButton::clicked, this, [this]() {
        emit markDoneRequested();
        close();
    });
}

void ReminderToast::popup() {
    // Anchor at the bottom-right of the primary screen's available area.
    QScreen *scr = QGuiApplication::primaryScreen();
    if (scr) {
        const QRect avail = scr->availableGeometry();
        const int margin = 24;
        move(avail.right() - width() - margin,
             avail.bottom() - height() - margin);
    }
    show();
    raise();
    startDismissTimer();

    // Play the system notification chime so the reminder is audible even
    // when the user isn't looking at the screen.
#ifdef Q_OS_WIN
    MessageBeep(MB_ICONASTERISK);
#else
    QApplication::beep();
#endif
}

void ReminderToast::showEvent(QShowEvent *e) {
    QWidget::showEvent(e);
    WindowBlurHelper::enableBlurBehind(this, /*dark=*/true,
                                       /*roundCorners=*/true);
}

void ReminderToast::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const bool opaqueFallback = WindowBlurHelper::useOpaqueFallback();

    p.setCompositionMode(QPainter::CompositionMode_Clear);
    p.fillRect(rect(), Qt::transparent);
    p.setCompositionMode(QPainter::CompositionMode_SourceOver);

    const qreal radius = 8.0;
    QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    QPainterPath body;
    body.addRoundedRect(r, radius, radius);
    p.fillPath(body, opaqueFallback ? QColor(24, 31, 43, 236)
                                    : QColor(18, 24, 36, 45));
    p.setPen(opaqueFallback ? QColor(255, 255, 255, 72)
                            : QColor(255, 255, 255, 45));
    p.setBrush(Qt::NoBrush);
    p.drawPath(body);
}

void ReminderToast::enterEvent(QEnterEvent *e) {
    QWidget::enterEvent(e);
    // Pause auto-dismiss while the user is interacting with the toast.
    if (dismissTimer_) dismissTimer_->stop();
}

void ReminderToast::leaveEvent(QEvent *e) {
    QWidget::leaveEvent(e);
    startDismissTimer();
}

void ReminderToast::startDismissTimer() {
    if (dismissTimer_) dismissTimer_->start();
}
