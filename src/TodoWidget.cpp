#include "TodoWidget.h"

#include "ITodoBackend.h"
#include "WindowBlurHelper.h"
#include "SettingsDialog.h"
#include "LocalTodoStore.h"

#include <QLabel>
#include <QListWidget>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QTimer>
#include <QPainter>
#include <QPainterPath>
#include <QMouseEvent>
#include <QCloseEvent>
#include <QDate>
#include <QDateTime>
#include <QFont>
#include <QToolButton>
#include <QMenu>
#include <QAction>
#include <QApplication>
#include <QMessageBox>
#include <QCheckBox>
#include <QFontMetrics>
#include <QWindow>
#include <QScreen>
#include <QLineEdit>
#include <QFrame>
#include <QResizeEvent>
#include <QPointer>
#include <QSystemTrayIcon>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QIcon>
#include <QPixmap>

#ifdef Q_OS_WIN
#  include <windows.h>
#  include <windowsx.h>
#endif

// --- ElideLabel -------------------------------------------------------------
// A QLabel that paints its text elided (ending with …) when narrower than
// the natural width, instead of clipping. minimumSizeHint returns zero width
// so the surrounding layout is free to shrink it below the text width.
class ElideLabel : public QLabel {
public:
    using QLabel::QLabel;

    void setFullText(const QString &t) {
        fullText_ = t;
        updateElided();
    }
    const QString &fullText() const { return fullText_; }

    QSize sizeHint() const override { return QSize(0, QLabel::sizeHint().height()); }
    QSize minimumSizeHint() const override { return QSize(0, QLabel::minimumSizeHint().height()); }

protected:
    void resizeEvent(QResizeEvent *e) override {
        QLabel::resizeEvent(e);
        updateElided();
    }

private:
    void updateElided() {
        if (fullText_.isEmpty()) { setText(QString()); return; }
        const QFontMetrics fm(font());
        setText(fm.elidedText(fullText_, Qt::ElideRight, qMax(0, width() - 2)));
    }
    QString fullText_;
};

// --- CountBadge -------------------------------------------------------------
// A small rounded pill that paints itself in a single antialiased QPainter
// path (no QSS rounded-border seams). Lives in the header layout so it aligns
// with the menu button automatically.
class CountBadge : public QWidget {
public:
    explicit CountBadge(QWidget *parent = nullptr) : QWidget(parent) {
        setFixedSize(24, 18);
        setAttribute(Qt::WA_TranslucentBackground);
    }
    void setState(int count, const QColor &color) {
        count_ = count;
        color_ = color;
        update();
    }
protected:
    void paintEvent(QPaintEvent *) override {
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
private:
    int count_ = 0;
    QColor color_ = QColor(120, 128, 140, 220);
};

namespace {

// ---------------- reminder persistence ----------------
// ~/.mtodo/notified.json keyed by ISO date so stale entries can be pruned.

QString notifiedPath() {
    return QDir::homePath() + "/.mtodo/notified.json";
}

QJsonObject loadNotifiedRoot() {
    QFile f(notifiedPath());
    if (!f.open(QIODevice::ReadOnly)) return {};
    const auto doc = QJsonDocument::fromJson(f.readAll());
    f.close();
    return doc.isObject() ? doc.object() : QJsonObject{};
}

QSet<QString> loadNotifiedForDate(const QDate &date) {
    const auto root = loadNotifiedRoot();
    const auto arr = root.value(date.toString(Qt::ISODate)).toArray();
    QSet<QString> out;
    for (const auto &v : arr) out.insert(v.toString());
    return out;
}

void saveNotifiedForDate(const QDate &date, const QSet<QString> &ids) {
    QJsonObject root = loadNotifiedRoot();
    QJsonArray arr;
    for (const auto &id : ids) arr.append(id);
    root[date.toString(Qt::ISODate)] = arr;

    // Prune entries older than 3 days.
    const QDate cutoff = date.addDays(-3);
    QStringList stale;
    for (auto it = root.begin(); it != root.end(); ++it) {
        const QDate d = QDate::fromString(it.key(), Qt::ISODate);
        if (d.isValid() && d < cutoff) stale << it.key();
    }
    for (const auto &k : stale) root.remove(k);

    const QString path = notifiedPath();
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return;
    f.write(QJsonDocument(root).toJson());
    f.close();
}

// Generate a simple "checklist" tray icon at startup so we don't need a
// resource file.
QIcon makeAppIcon() {
    QPixmap pm(64, 64);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setBrush(QColor(45, 127, 211));
    p.setPen(Qt::NoPen);
    p.drawRoundedRect(QRectF(4, 4, 56, 56), 12, 12);
    QPen pen(Qt::white, 6);
    pen.setCapStyle(Qt::RoundCap);
    pen.setJoinStyle(Qt::RoundJoin);
    p.setPen(pen);
    p.drawLine(QPointF(18, 34), QPointF(28, 44));
    p.drawLine(QPointF(28, 44), QPointF(46, 22));
    return QIcon(pm);
}

// Paint a 2-arrows-into-corner "shrink" icon into a QPixmap at `size`.
QIcon makeShrinkIcon(int size = 18, const QColor &color = QColor("#E6EDF5")) {
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    QPen pen(color, 1.5);
    pen.setCapStyle(Qt::RoundCap);
    pen.setJoinStyle(Qt::RoundJoin);
    p.setPen(pen);

    const qreal s = size;
    const qreal pad = s * 0.18;   // inset from edge
    const qreal arm = s * 0.28;   // arm length of each L
    const qreal m = s * 0.50;     // center

    // Top-left arrow: diagonal line from (m-1, m-1) to (pad, pad), plus an
    // "L" at the outer end pointing into the corner.
    p.drawLine(QPointF(m - 1, m - 1), QPointF(pad, pad));
    p.drawLine(QPointF(pad, pad), QPointF(pad + arm, pad));
    p.drawLine(QPointF(pad, pad), QPointF(pad, pad + arm));

    // Bottom-right arrow: mirror.
    p.drawLine(QPointF(m + 1, m + 1), QPointF(s - pad, s - pad));
    p.drawLine(QPointF(s - pad, s - pad), QPointF(s - pad - arm, s - pad));
    p.drawLine(QPointF(s - pad, s - pad), QPointF(s - pad, s - pad - arm));

    return QIcon(pm);
}

// Apply MPaste-style frosted blur + QSS to a QMenu.
void applyFrostedMenu(QMenu *menu) {
    if (!menu) return;
    menu->setAttribute(Qt::WA_TranslucentBackground);
    menu->setWindowFlags(menu->windowFlags() | Qt::FramelessWindowHint |
                         Qt::NoDropShadowWindowHint);
    menu->setStyleSheet(QStringLiteral(
        "QMenu {"
        "   background-color: transparent;"
        "   border: 1px solid rgba(255, 255, 255, 30);"
        "   border-radius: 8px;"
        "   padding: 6px 0px;"
        "   color: #D6DEE8;"
        "   font-size: 13px;"
        "}"
        "QMenu::item {"
        "   padding: 6px 28px 6px 16px;"
        "   border-radius: 6px;"
        "   margin: 1px 6px;"
        "   color: #D6DEE8;"
        "}"
        "QMenu::item:selected {"
        "   background-color: rgba(255, 255, 255, 22);"
        "   color: #FFFFFF;"
        "}"
        "QMenu::separator {"
        "   height: 1px;"
        "   background: rgba(255, 255, 255, 20);"
        "   margin: 4px 12px;"
        "}"));
    QObject::connect(menu, &QMenu::aboutToShow, menu, [menu]() {
        WindowBlurHelper::enableBlurBehind(menu, true);
    });
}



// Priority → title color. Normal (5) stays white; others get accent colors.
QColor priorityColor(int priority) {
    switch (priority) {
        case 1:  return QColor(255, 106,  94);  // very-high — red
        case 2:  return QColor(255, 170,  80);  // high — orange
        case 8:  return QColor(168, 186, 206);  // low — cool gray
        case 9:  return QColor(128, 145, 163);  // very-low — dim
        default: return QColor(240, 244, 250);  // normal — near-white
    }
}

QString formatTimePart(const TodoItem &t) {
    if (t.startTime.isValid() && t.hasSpecificTime) {
        QString s = t.startTime.toString("HH:mm");
        if (t.endTime.isValid() && t.endTime != t.startTime)
            s += "-" + t.endTime.toString("HH:mm");
        return s;
    }
    return QStringLiteral("全天");
}

// Build a row widget: [checkbox] [title / meta] [× delete, optional]
// The caller is responsible for connecting the QCheckBox::toggled signal to
// whatever persistence logic is needed (use findChild with "TodoRowCheck" /
// "TodoRowTitle" to get the inner widgets). makeTodoRow only wires the
// internal strike-through visual.
QWidget *makeTodoRow(const TodoItem &t,
                     std::function<void()> onDelete = nullptr) {
    auto *row = new QWidget;
    row->setAttribute(Qt::WA_TranslucentBackground);
    row->setObjectName("TodoRow");

    auto *h = new QHBoxLayout(row);
    h->setContentsMargins(4, t.local ? 2 : 4, 10, t.local ? 2 : 4);
    h->setSpacing(7);

    auto *cb = new QCheckBox();
    cb->setObjectName(QStringLiteral("TodoRowCheck"));
    cb->setFocusPolicy(Qt::NoFocus);
    cb->setCursor(Qt::PointingHandCursor);
    // Qt's QSS QCheckBox layout reserves the indicator rect PLUS the widget's
    // internal padding/bevel. Keep ~2 px slack around the indicator so the
    // full 4-edge border renders inside the visible rect.
    cb->setFixedSize(16, 16);
    cb->setContentsMargins(0, 0, 0, 0);

    // Border color follows the priority-based title color. Full-alpha border
    // paints cleanly even on a translucent backdrop (no corner seams).
    {
        const QColor tc = priorityColor(t.priority);
        const QString col = QString("rgb(%1,%2,%3)").arg(tc.red()).arg(tc.green()).arg(tc.blue());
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
    // Done items get muted gray regardless of original priority color.
    QColor tc = t.done ? QColor(140, 152, 168) : priorityColor(t.priority);
    const int titleAlpha = t.done ? 170 : 240;
    title->setStyleSheet(QString("color: rgba(%1,%2,%3,%4); background: transparent;")
                             .arg(tc.red()).arg(tc.green()).arg(tc.blue()).arg(titleAlpha));
    title->setFullText(t.name);

    col->addWidget(title);
    if (!t.local) {
        // Remote items get a second line with time / project; local items
        // are compact single-line rows.
        auto *meta = new ElideLabel();
        meta->setAttribute(Qt::WA_TranslucentBackground);
        QString metaText = formatTimePart(t);
        if (!t.projectName.isEmpty()) metaText += "  ·  " + t.projectName;
        meta->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        meta->setMinimumWidth(0);
        meta->setStyleSheet(QString(
            "color: rgba(200,212,228,%1); font-size: 11px; background: transparent;")
            .arg(t.done ? 110 : 160));
        meta->setFullText(metaText);
        col->addWidget(meta);
    }
    h->addLayout(col, 1);

    if (onDelete) {
        auto *del = new QToolButton();
        del->setText(QStringLiteral("×"));
        del->setFocusPolicy(Qt::NoFocus);
        del->setCursor(Qt::PointingHandCursor);
        del->setToolTip(QStringLiteral("删除"));
        del->setFixedSize(16, 16);
        del->setStyleSheet(
            "QToolButton {"
            "  color: rgba(200,210,225,140);"
            "  background: transparent;"
            "  border: none;"
            "  font-size: 15px;"
            "  font-weight: bold;"
            "  padding: 0;"
            "  margin: 0;"
            "}"
            "QToolButton:hover { color: rgba(255,110,100,235); }");
        QObject::connect(del, &QToolButton::clicked, row,
                         [fn = std::move(onDelete)]() { fn(); });
        h->addWidget(del, 0, Qt::AlignVCenter);
    }

    // Strike-through the title when toggled. Persistence & revert are wired
    // by populateList.
    QObject::connect(cb, &QCheckBox::toggled, title, [title](bool on) {
        QFont f = title->font();
        f.setStrikeOut(on);
        title->setFont(f);
    });

    // Apply initial done state WITHOUT firing the handlers — we don't want
    // the first render to re-save the store or trigger a refresh loop.
    if (t.done) {
        QSignalBlocker blocker(cb);
        cb->setChecked(true);
    }

    return row;
}

} // namespace

TodoWidget::TodoWidget(Config cfg, BackendFactory factory, QWidget *parent)
    : QWidget(parent), cfg_(std::move(cfg)), factory_(std::move(factory)) {
    setWindowFlags(Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::Tool |
                   Qt::NoDropShadowWindowHint);
    setAttribute(Qt::WA_TranslucentBackground);
    setWindowTitle("MTodo");
    setMouseTracking(true);
    setMinimumSize(220, 220);
    resize(300, 400);

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(6, 6, 8, 6);
    root->setSpacing(4);

    auto *header = new QHBoxLayout();
    header->setContentsMargins(4, 0, 0, 2);
    header->setSpacing(6);

    titleLabel_ = new QLabel(QStringLiteral("今日待办"));
    QFont f = titleLabel_->font();
    f.setPointSizeF(f.pointSizeF() + 1);
    f.setBold(true);
    titleLabel_->setFont(f);
    header->addWidget(titleLabel_, 0, Qt::AlignVCenter);
    header->addStretch();

    badge_ = new CountBadge();
    header->addWidget(badge_, 0, Qt::AlignVCenter);

    minimizeButton_ = new QToolButton();
    minimizeButton_->setCursor(Qt::PointingHandCursor);
    minimizeButton_->setToolTip(QStringLiteral("收起"));
    minimizeButton_->setFixedSize(22, 22);
    minimizeButton_->setIcon(makeShrinkIcon(16));
    minimizeButton_->setIconSize(QSize(16, 16));
    minimizeButton_->setStyleSheet(
        "QToolButton { background-color: #2A3342; border: none; border-radius: 11px; }"
        "QToolButton:hover { background-color: #323C4E; }");
    connect(minimizeButton_, &QToolButton::clicked,
            this, &TodoWidget::toggleMinimized);
    header->addWidget(minimizeButton_, 0, Qt::AlignVCenter);

    menuButton_ = new QToolButton();
    menuButton_->setText(QStringLiteral("≡"));
    menuButton_->setCursor(Qt::PointingHandCursor);
    menuButton_->setToolTip(QStringLiteral("菜单"));
    menuButton_->setFixedSize(22, 22);
    menuButton_->setStyleSheet(
        "QToolButton { color: #E6EDF5; background-color: #2A3342;"
        " border: none; border-radius: 11px; font-size: 14px; font-weight: bold; }"
        "QToolButton:hover { background-color: #323C4E; }");
    connect(menuButton_, &QToolButton::clicked, this, &TodoWidget::openMenu);
    header->addWidget(menuButton_, 0, Qt::AlignVCenter);
    root->addLayout(header);

    list_ = new QListWidget();
    list_->setSelectionMode(QAbstractItemView::NoSelection);
    list_->setFocusPolicy(Qt::NoFocus);
    list_->setFrameShape(QFrame::NoFrame);
    list_->setAttribute(Qt::WA_TranslucentBackground);
    list_->viewport()->setAutoFillBackground(false);
    list_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list_->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    list_->setTextElideMode(Qt::ElideRight);
    list_->setUniformItemSizes(false);
    root->addWidget(list_, 1);

    // --- separator between the synced list and the local section ---
    separator_ = new QFrame();
    separator_->setFrameShape(QFrame::NoFrame);
    separator_->setFixedHeight(1);
    separator_->setAttribute(Qt::WA_StyledBackground, true);
    separator_->setStyleSheet("background-color: rgba(255,255,255,35);");
    root->addWidget(separator_);

    // --- local section label ---
    localSectionLabel_ = new QLabel(QStringLiteral("本地"));
    {
        QFont sf = localSectionLabel_->font();
        sf.setPointSizeF(sf.pointSizeF() - 1.0);
        sf.setBold(true);
        localSectionLabel_->setFont(sf);
        localSectionLabel_->setStyleSheet(
            "color: rgba(143, 183, 226, 220); "
            "background: transparent; "
            "padding: 2px 4px 0 4px;");
    }
    root->addWidget(localSectionLabel_);

    // --- local-only list (shorter, bounded height so the remote list keeps
    //     most of the vertical space) ---
    localList_ = new QListWidget();
    localList_->setSelectionMode(QAbstractItemView::NoSelection);
    localList_->setFocusPolicy(Qt::NoFocus);
    localList_->setFrameShape(QFrame::NoFrame);
    localList_->setAttribute(Qt::WA_TranslucentBackground);
    localList_->viewport()->setAutoFillBackground(false);
    localList_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    localList_->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    localList_->setTextElideMode(Qt::ElideRight);
    localList_->setUniformItemSizes(false);
    localList_->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    // Vertical policy "Preferred" so the layout can shrink below maxHeight.
    localList_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    root->addWidget(localList_, 0);

    // --- local quick-add input: stored only on this machine ---
    quickAdd_ = new QLineEdit();
    quickAdd_->setPlaceholderText(QStringLiteral("+ 添加本地待办（不会同步）"));
    quickAdd_->setClearButtonEnabled(false);
    // Frosted input: translucent fill lets the DWM acrylic blur show through,
    // opaque border keeps the rounded corners crisp (no QSS seam artifacts).
    quickAdd_->setStyleSheet(QStringLiteral(
        "QLineEdit {"
        "  background-color: rgba(255, 255, 255, 22);"
        "  border: 1px solid #3A4552;"
        "  border-radius: 6px;"
        "  padding: 3px 8px;"
        "  color: #E6EDF5;"
        "  selection-background-color: #2D7FD3;"
        "}"
        "QLineEdit:hover {"
        "  background-color: rgba(255, 255, 255, 32);"
        "  border: 1px solid #4A5665;"
        "}"
        "QLineEdit:focus {"
        "  background-color: rgba(255, 255, 255, 38);"
        "  border: 1px solid #2D7FD3;"
        "}"));
    {
        QPalette pal = quickAdd_->palette();
        pal.setColor(QPalette::PlaceholderText, QColor(180, 195, 215, 140));
        quickAdd_->setPalette(pal);
    }
    connect(quickAdd_, &QLineEdit::returnPressed, this, &TodoWidget::onQuickAdd);
    root->addWidget(quickAdd_);

    statusLabel_ = new QLabel();
    statusLabel_->setWordWrap(false);
    statusLabel_->setStyleSheet(
        "color: rgba(255,255,255,140); font-size: 10px; padding: 0 2px;");
    root->addWidget(statusLabel_);

    const QString fg = cfg_.dark ? "rgba(240,244,250,230)" : "rgba(25,28,35,230)";
    // Scope selectors to TodoWidget so child dialogs (QMessageBox, SettingsDialog)
    // don't inherit the translucent-on-light palette and turn into invisible text.
    setStyleSheet(QString(
        "TodoWidget > QLabel { color: %1; background: transparent; }"
        "TodoWidget QListWidget { background: transparent; color: %1; font-size: 13px; }"
        "TodoWidget QListWidget::item { padding: 0; margin: 1px 0; border-radius: 8px; }"
        "TodoWidget QListWidget::item:hover { background: rgba(255,255,255,22); }"
        "TodoWidget QCheckBox { background: transparent; spacing: 0; padding: 0; margin: 0; }"
        "TodoWidget QCheckBox::indicator {"
        "    width: 16px; height: 16px;"
        "    border: 1px solid #3A4552;"
        "    border-radius: 3px;"
        "    background-color: #1C2330;"
        "}"
        "TodoWidget QCheckBox::indicator:hover {"
        "    border: 1px solid #4A5665;"
        "    background-color: #222A38;"
        "}"
        "TodoWidget QCheckBox::indicator:checked {"
        "    border: 1px solid #2D7FD3;"
        "    background-color: #2D7FD3;"
        "}"
    ).arg(fg));

    timer_ = new QTimer(this);
    timer_->setInterval(std::max(15, cfg_.refreshSeconds) * 1000);
    connect(timer_, &QTimer::timeout, this, &TodoWidget::refresh);
    timer_->start();

    // System tray for due-time notifications.
    if (QSystemTrayIcon::isSystemTrayAvailable()) {
        tray_ = new QSystemTrayIcon(this);
        tray_->setIcon(makeAppIcon());
        tray_->setToolTip(QStringLiteral("MTodo"));
        // Clicking the balloon or the tray icon restores / focuses the widget.
        connect(tray_, &QSystemTrayIcon::messageClicked, this, [this]() {
            if (minimized_) setMinimizedMode(false);
            raise();
            activateWindow();
        });
        connect(tray_, &QSystemTrayIcon::activated, this,
                [this](QSystemTrayIcon::ActivationReason reason) {
                    if (reason == QSystemTrayIcon::Trigger ||
                        reason == QSystemTrayIcon::DoubleClick) {
                        if (minimized_) setMinimizedMode(false);
                        raise();
                        activateWindow();
                    }
                });
        tray_->show();
    }

    notifiedIds_ = loadNotifiedForDate(QDate::currentDate());

    // Minute-level timer to fire reminders even between refreshes.
    reminderTimer_ = new QTimer(this);
    reminderTimer_->setInterval(30 * 1000);
    connect(reminderTimer_, &QTimer::timeout, this, &TodoWidget::checkDueReminders);
    reminderTimer_->start();

    rebuildBackend();
    QTimer::singleShot(0, this, &TodoWidget::refresh);
}

void TodoWidget::rebuildBackend() {
    if (backend_) {
        backend_->deleteLater();
        backend_ = nullptr;
    }
    backend_ = factory_(cfg_);
    if (backend_) backend_->setParent(this);
}

void TodoWidget::openMenu() {
    QMenu menu(this);
    applyFrostedMenu(&menu);
    menu.addAction(QStringLiteral("立即刷新"), this, &TodoWidget::refresh);
    menu.addAction(QStringLiteral("设置…"), this, &TodoWidget::openSettings);
    menu.addSeparator();
    menu.addAction(QStringLiteral("退出"), qApp, &QApplication::quit);
    // Align the menu's right edge with the menu button's right edge.
    QSize mSize = menu.sizeHint();
    QPoint pos = menuButton_->mapToGlobal(
        QPoint(menuButton_->width() - mSize.width(), menuButton_->height() + 4));
    menu.exec(pos);
}

void TodoWidget::openSettings() {
    SettingsDialog dlg(cfg_, this);
    if (dlg.exec() != QDialog::Accepted) return;
    cfg_ = dlg.result();
    QString err;
    if (!cfg_.save(&err)) {
        QMessageBox::warning(this, "MTodo", err);
        return;
    }
    timer_->setInterval(std::max(15, cfg_.refreshSeconds) * 1000);
    rebuildBackend();
    refresh();
}

void TodoWidget::showEvent(QShowEvent *e) {
    QWidget::showEvent(e);
    if (!blurApplied_) {
        WindowBlurHelper::enableBlurBehind(this, cfg_.dark);
        blurApplied_ = true;
    }
    // Hook into screen changes once the QWindow is available, so we can
    // restore the original physical size when the window crosses a DPI
    // boundary between monitors.
    if (!screenHookInstalled_ && windowHandle()) {
        lockedPhysicalSize_ = size() * devicePixelRatioF();
        connect(windowHandle(), &QWindow::screenChanged, this,
                [this](QScreen *scr) {
                    if (!scr || !lockedPhysicalSize_.isValid()) return;
                    const qreal dpr = scr->devicePixelRatio();
                    const QSize newLogical(
                        qRound(lockedPhysicalSize_.width()  / dpr),
                        qRound(lockedPhysicalSize_.height() / dpr));
                    if (newLogical != size()) {
                        inScreenChange_ = true;
                        resize(newLogical);
                        inScreenChange_ = false;
                    }
                });
        screenHookInstalled_ = true;
    }
}

void TodoWidget::resizeEvent(QResizeEvent *e) {
    QWidget::resizeEvent(e);
    // Only record the "user intended" physical size on deliberate resizes.
    // Ignore resizes we triggered ourselves in response to a screen change.
    if (!inScreenChange_) {
        const qreal dpr = devicePixelRatioF();
        lockedPhysicalSize_ = QSize(
            qRound(e->size().width()  * dpr),
            qRound(e->size().height() * dpr));
    }
}

void TodoWidget::hideEvent(QHideEvent *e) {
    QWidget::hideEvent(e);
    QTimer::singleShot(0, this, [this] { show(); raise(); });
}

void TodoWidget::closeEvent(QCloseEvent *e) {
    e->ignore();
}

void TodoWidget::mousePressEvent(QMouseEvent *e) {
    if (e->button() == Qt::LeftButton) {
        dragging_ = true;
        dragOffset_ = e->globalPosition().toPoint() - frameGeometry().topLeft();
    }
    QWidget::mousePressEvent(e);
}

void TodoWidget::mouseMoveEvent(QMouseEvent *e) {
    if (dragging_ && (e->buttons() & Qt::LeftButton)) {
        move(e->globalPosition().toPoint() - dragOffset_);
    }
    QWidget::mouseMoveEvent(e);
}

void TodoWidget::mouseDoubleClickEvent(QMouseEvent *e) {
    if (minimized_ && e->button() == Qt::LeftButton) {
        dragging_ = false; // the press that preceded the double-click set this
        setMinimizedMode(false);
        e->accept();
        return;
    }
    QWidget::mouseDoubleClickEvent(e);
}

bool TodoWidget::nativeEvent(const QByteArray &eventType, void *message, qintptr *result) {
#ifdef Q_OS_WIN
    if (eventType == "windows_generic_MSG") {
        MSG *msg = static_cast<MSG *>(message);
        if (minimized_) {
            // No edge-resize in the tiny pill — skip hit-testing.
            return QWidget::nativeEvent(eventType, message, result);
        }
        if (msg->message == WM_NCHITTEST) {
            const int bw = 6; // resize grip thickness in px
            POINT pt{ GET_X_LPARAM(msg->lParam), GET_Y_LPARAM(msg->lParam) };
            RECT wr;
            GetWindowRect(reinterpret_cast<HWND>(winId()), &wr);
            const int x = pt.x - wr.left;
            const int y = pt.y - wr.top;
            const int w = wr.right - wr.left;
            const int h = wr.bottom - wr.top;
            const bool left   = x >= 0 && x <  bw;
            const bool right  = x <= w && x >= w - bw;
            const bool top    = y >= 0 && y <  bw;
            const bool bottom = y <= h && y >= h - bw;
            // Corners are intentionally NOT resize zones — drop them through
            // to default handling so the user can only resize via edges.
            if ((left || right) && (top || bottom)) {
                // fall through
            } else if (left)   { *result = HTLEFT;   return true; }
            else if (right)    { *result = HTRIGHT;  return true; }
            else if (top)      { *result = HTTOP;    return true; }
            else if (bottom)   { *result = HTBOTTOM; return true; }
        }
    }
#else
    Q_UNUSED(eventType);
    Q_UNUSED(message);
    Q_UNUSED(result);
#endif
    return QWidget::nativeEvent(eventType, message, result);
}

QColor TodoWidget::badgeColor() const {
    if (count_ == 0) return QColor(120, 128, 140, 220);
    if (topPriority_ <= 2) return QColor(235, 64, 52, 235);
    if (topPriority_ <= 5) return QColor(245, 158, 11, 235);
    return QColor(34, 170, 90, 235);
}

void TodoWidget::paintEvent(QPaintEvent *e) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);

    // 1. Clear every pixel to true transparent so the square corners outside
    //    our rounded shape don't show any residual/stale layer. Combined with
    //    DWM corner rounding (DWMWCP_ROUND set in WindowBlurHelper) this makes
    //    the 4 corners fully clip the acrylic blur and anything behind.
    p.setCompositionMode(QPainter::CompositionMode_Clear);
    p.fillRect(rect(), Qt::transparent);
    p.setCompositionMode(QPainter::CompositionMode_SourceOver);

    if (minimized_) {
        // ----- minimized mode: pill with count + caption -----
        const qreal radius = rect().height() / 2.0;
        QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);

        // 1. Dark body — alpha bumped since we disable DWM blur in mini mode.
        QPainterPath body;
        body.addRoundedRect(r, radius, radius);
        p.fillPath(body, QColor(18, 24, 36, 215));

        // 2. Priority-colored accent disc on the left (with number).
        const qreal pad = 6.0;
        const qreal disc = rect().height() - pad * 2.0;
        const QRectF discRect(r.left() + pad, r.top() + pad, disc, disc);
        p.setBrush(badgeColor());
        p.setPen(Qt::NoPen);
        p.drawEllipse(discRect);

        // 3. Count number inside the disc.
        {
            QFont nf = font();
            nf.setBold(true);
            nf.setPointSizeF(disc * 0.46);
            p.setFont(nf);
            p.setPen(QColor(255, 255, 255, 250));
            p.drawText(discRect, Qt::AlignCenter, QString::number(count_));
        }

        // 4. Caption on the right — "今日待办" / "双击展开" stacked.
        const qreal textLeft = discRect.right() + 10;
        const QRectF textRect(textLeft, r.top() + 4,
                              r.right() - textLeft - 10, r.height() - 8);
        {
            QFont big = font();
            big.setBold(true);
            big.setPointSizeF(font().pointSizeF() + 1.0);
            p.setFont(big);
            p.setPen(QColor(240, 244, 250, 240));
            QRectF topRect = textRect;
            topRect.setHeight(textRect.height() / 2.0 + 2);
            p.drawText(topRect, Qt::AlignLeft | Qt::AlignBottom,
                       QStringLiteral("今日待办"));
        }
        {
            QFont sub = font();
            sub.setPointSizeF(font().pointSizeF() - 1.5);
            p.setFont(sub);
            p.setPen(QColor(180, 195, 215, 170));
            QRectF botRect = textRect;
            botRect.setTop(textRect.top() + textRect.height() / 2.0 + 1);
            p.drawText(botRect, Qt::AlignLeft | Qt::AlignTop,
                       QStringLiteral("双击展开"));
        }

        // 5. Thin luminous edge.
        QPen edge(QColor(255, 255, 255, 50));
        edge.setWidth(1);
        p.setPen(edge);
        p.setBrush(Qt::NoBrush);
        p.drawPath(body);

        QWidget::paintEvent(e);
        return;
    }

    const qreal radius = 12.0;
    QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);

    // 2. Rounded translucent body (a single path → no seams). Very low alpha
    //    so the DWM acrylic blur dominates and the window looks properly
    //    frosted — only a faint dark tint on top of the blurred backdrop.
    QPainterPath body;
    body.addRoundedRect(r, radius, radius);
    p.fillPath(body, cfg_.dark ? QColor(18, 24, 36, 45) : QColor(245, 248, 252, 55));

    // 3. Thin luminous edge.
    QPen edge(QColor(255, 255, 255, 40));
    edge.setWidth(1);
    p.setPen(edge);
    p.setBrush(Qt::NoBrush);
    p.drawPath(body);

    QWidget::paintEvent(e);
}

void TodoWidget::populateList(QListWidget *list, const QList<TodoItem> &items) {
    list->clear();
    for (const auto &t : items) {
        // Only unfinished items contribute to the "top priority" color.
        if (!t.done && t.priority < topPriority_) topPriority_ = t.priority;
        const QString id = t.id;
        const bool isLocal = t.local;

        std::function<void()> onDelete;
        if (isLocal) {
            onDelete = [this, id]() {
                LocalTodoStore::remove(id);
                refresh();
            };
        }

        auto *row = makeTodoRow(t, std::move(onDelete));
        auto *cb = row->findChild<QCheckBox *>(QStringLiteral("TodoRowCheck"));
        auto *title = row->findChild<QLabel *>(QStringLiteral("TodoRowTitle"));

        // QPointer guards against async callbacks that come back after the
        // row widgets were destroyed by a refresh.
        QPointer<QCheckBox> cbp(cb);
        QPointer<QLabel> titlep(title);

        const auto revert = [cbp, titlep](bool wantChecked) {
            if (cbp) {
                QSignalBlocker blocker(cbp.data());
                cbp->setChecked(!wantChecked);
            }
            if (titlep) {
                QFont f = titlep->font();
                f.setStrikeOut(!wantChecked);
                titlep->setFont(f);
            }
        };

        if (cb) {
            if (isLocal) {
                // Local: persist to the JSON store, then refresh. Failures
                // shouldn't happen for local writes, but we still revert on
                // a write error for safety.
                connect(cb, &QCheckBox::toggled, this,
                        [this, id, revert](bool checked) {
                    LocalTodoStore::setDone(id, checked);
                    QTimer::singleShot(180, this, &TodoWidget::refresh);
                });
            } else {
                // Remote: call backend; on failure revert the checkbox so
                // the UI mirrors the real server state.
                connect(cb, &QCheckBox::toggled, this,
                        [this, id, revert](bool checked) {
                    if (!backend_) {
                        revert(checked);
                        statusLabel_->setText(QStringLiteral("未连接后台，无法修改状态"));
                        return;
                    }
                    statusLabel_->setText(QStringLiteral("正在更新…"));
                    backend_->setTaskDone(id, checked,
                        [this, revert, checked](bool ok, const QString &err) {
                            if (!ok) {
                                revert(checked);
                                statusLabel_->setText(
                                    QStringLiteral("更新失败: ") + err);
                            } else {
                                statusLabel_->setText(checked
                                    ? QStringLiteral("已标记为完成")
                                    : QStringLiteral("已恢复为未完成"));
                            }
                        });
                });
            }
        }

        auto *li = new QListWidgetItem();
        // Tighter rows — single-line local, two-line remote.
        li->setSizeHint(QSize(0, t.local ? 26 : 38));
        list->addItem(li);
        list->setItemWidget(li, row);
    }
}

void TodoWidget::applyItems(const QList<TodoItem> &remoteItems,
                            const QList<TodoItem> &localItems) {
    lastRemoteItems_ = remoteItems;
    topPriority_ = 9;

    // Badge count: only UNFINISHED items contribute. Backend items are
    // already filtered to undone; local items may include done ones.
    int unfinishedLocal = 0;
    for (const auto &t : localItems) if (!t.done) ++unfinishedLocal;
    count_ = remoteItems.size() + unfinishedLocal;

    // Top list: backend items.
    populateList(list_, remoteItems);
    if (remoteItems.isEmpty()) {
        auto *li = new QListWidgetItem(QStringLiteral("今天没有待办 ✓"));
        li->setForeground(QColor(180, 200, 180));
        li->setTextAlignment(Qt::AlignCenter);
        li->setSizeHint(QSize(0, 46));
        list_->addItem(li);
    }

    // Bottom list: local-only items, sorted undone→done by the store.
    populateList(localList_, localItems);

    // Cap the local list so it never hogs space from the remote list — the
    // excess scrolls. 5 rows @ 28px + a small margin.
    const int kLocalCapPx = 28 * 5 + 4;
    const int localRows = localItems.size();
    const int preferredH = localRows == 0 ? 0
                                           : qMin(kLocalCapPx, localRows * 28 + 4);
    // Crucial: keep min at 0 so the layout can shrink the list when the
    // window is too small; the list's own vertical scrollbar then appears.
    // setFixedHeight would lock min=max and cause the local list to overlap
    // the quick-add row and status label.
    localList_->setMinimumHeight(0);
    localList_->setMaximumHeight(preferredH);
    localList_->setVisible(localRows > 0);

    badge_->setState(count_, badgeColor());
    checkDueReminders();
    update();
}

void TodoWidget::checkDueReminders() {
    if (!tray_) return;
    const QDate today = QDate::currentDate();
    // Midnight roll-over: start tomorrow fresh.
    static QDate lastNotifiedDate = today;
    if (today != lastNotifiedDate) {
        notifiedIds_ = loadNotifiedForDate(today);
        lastNotifiedDate = today;
    }

    const QDateTime now = QDateTime::currentDateTime();
    bool changed = false;

    for (const auto &t : lastRemoteItems_) {
        if (t.done) continue;
        if (!t.hasSpecificTime) continue;     // skip all-day tasks
        if (!t.startTime.isValid()) continue;
        if (notifiedIds_.contains(t.id)) continue;

        const qint64 msPast = t.startTime.msecsTo(now);
        // Fire within a 5-minute window after the start time. Tasks whose
        // start time is in the future don't fire; tasks whose start time
        // passed more than 5 minutes ago are considered stale (e.g. the
        // app was closed) and we silently skip them.
        if (msPast < 0) continue;
        if (msPast > 5 * 60 * 1000) {
            notifiedIds_.insert(t.id); // mark to avoid future stale checks
            changed = true;
            continue;
        }

        QString title = QStringLiteral("该开始: ") + t.name;
        QString body;
        if (t.hasSpecificTime) {
            body = t.startTime.toString("HH:mm");
            if (t.endTime.isValid() && t.endTime != t.startTime) {
                body += "-" + t.endTime.toString("HH:mm");
            }
        }
        if (!t.projectName.isEmpty()) {
            if (!body.isEmpty()) body += "  ·  ";
            body += t.projectName;
        }
        if (body.isEmpty()) body = t.name;

        tray_->showMessage(title, body, QSystemTrayIcon::Information, 10000);
        notifiedIds_.insert(t.id);
        changed = true;
    }

    if (changed) saveNotifiedForDate(today, notifiedIds_);
}

void TodoWidget::onQuickAdd() {
    const QString text = quickAdd_->text().trimmed();
    if (text.isEmpty()) return;
    LocalTodoStore::add(text, QDate::currentDate());
    quickAdd_->clear();
    refresh();
}

void TodoWidget::toggleMinimized() {
    setMinimizedMode(!minimized_);
}

void TodoWidget::setMinimizedMode(bool on) {
    if (on == minimized_) return;
    minimized_ = on;

    const auto setVisibleChild = [&](QWidget *w) {
        if (w) w->setVisible(!on);
    };
    setVisibleChild(titleLabel_);
    setVisibleChild(minimizeButton_);
    setVisibleChild(menuButton_);
    setVisibleChild(badge_);          // we'll paint a big one ourselves
    setVisibleChild(list_);
    setVisibleChild(separator_);
    setVisibleChild(localSectionLabel_);
    setVisibleChild(localList_);
    setVisibleChild(quickAdd_);
    setVisibleChild(statusLabel_);

    if (on) {
        savedGeometry_ = geometry();
        const int miniW = 148, miniH = 52;
        setMinimumSize(miniW, miniH);
        setMaximumSize(miniW, miniH);
        // Anchor the mini pill to where the full window's top-right was.
        const QRect g = savedGeometry_;
        setGeometry(g.right() - miniW + 1, g.top(), miniW, miniH);

        // Stadium-shaped window mask so the HWND itself is pill-shaped.
        const int h = miniH;
        const int w = miniW;
        QRegion pill;
        pill += QRegion(0, 0, h, h, QRegion::Ellipse);
        pill += QRegion(w - h, 0, h, h, QRegion::Ellipse);
        pill += QRect(h / 2, 0, w - h, h);
        setMask(pill);

        // DISABLE the acrylic blur: when minimized we don't want DWM drawing
        // any backdrop behind us, because DWM's rectangular backdrop leaks
        // past our pill-shaped paint and looks like a "second layer" at the
        // corners. Our own painted translucent fill is enough for the pill.
        WindowBlurHelper::disableBlurBehind(this);
    } else {
        clearMask();
        setMaximumSize(QWIDGETSIZE_MAX, QWIDGETSIZE_MAX);
        setMinimumSize(220, 220);
        if (savedGeometry_.isValid()) {
            setGeometry(savedGeometry_);
        } else {
            resize(300, 400);
        }
        lockedPhysicalSize_ = size() * devicePixelRatioF();
        // Re-enable the acrylic blur behind the big window.
        WindowBlurHelper::enableBlurBehind(this, cfg_.dark);
    }
    update();
}

void TodoWidget::refresh() {
    const QDate today = QDate::currentDate();
    const QList<TodoItem> localItems = LocalTodoStore::loadForDate(today);

    if (!cfg_.isConfigured() || !backend_) {
        // Backend unconfigured — show a hint in the top list and still let the
        // user add / check off local items in the bottom section.
        list_->clear();
        count_ = localItems.size();
        topPriority_ = 9;
        auto *hint = new QListWidgetItem(QStringLiteral(
            "尚未配置日程账号\n\n点击右上角 ≡ → 设置…\n"
            "或在下方添加本地待办"));
        hint->setForeground(QColor(220, 225, 235));
        hint->setTextAlignment(Qt::AlignCenter);
        hint->setSizeHint(QSize(0, 80));
        list_->addItem(hint);

        populateList(localList_, localItems);
        const int localRows = localItems.size();
        const int kCap = 28 * 5 + 4;
        localList_->setMinimumHeight(0);
        localList_->setMaximumHeight(localRows == 0 ? 0
                                                     : qMin(kCap, localRows * 28 + 4));
        localList_->setVisible(localRows > 0);
        badge_->setState(count_, badgeColor());
        statusLabel_->setText(QStringLiteral("未配置后台"));
        update();
        return;
    }

    statusLabel_->setText(QStringLiteral("正在刷新…"));
    backend_->fetchTodosForDate(today,
        [this, localItems](const QList<TodoItem> &items, const QString &err) {
            if (!err.isEmpty()) {
                applyItems({}, localItems);
                statusLabel_->setText(QStringLiteral("错误: ") + err);
                return;
            }
            applyItems(items, localItems);
            statusLabel_->setText(QStringLiteral("更新于 ") +
                                  QDateTime::currentDateTime().toString("HH:mm:ss"));
        });
}
