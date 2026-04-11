#include "TodoWidget.h"

#include "ITodoBackend.h"
#include "WindowBlurHelper.h"
#include "SettingsDialog.h"
#include "AboutDialog.h"
#include "LocalTodoStore.h"
#include "TodoRepository.h"
#include "AppIcon.h"
#include "TodoRowWidget.h"
#include "IconFactory.h"
#include "FrostedMenu.h"
#include "ReminderService.h"
#include "QuickAddService.h"
#include "SurfacePainter.h"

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
#include <QLineEdit>
#include <QFrame>
#include <QResizeEvent>
#include <QPointer>
#include <QShortcut>
#include <QKeySequence>
#include <QSystemTrayIcon>
#include <QFileSystemWatcher>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QIcon>
#include <QPixmap>
#include <QDesktopServices>
#include <QUrl>

#ifdef Q_OS_WIN
#  include <dwmapi.h>
#endif

namespace {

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

    // Window icon — shows in Alt-Tab and Task Manager for this process.
    setWindowIcon(makeAppIconMulti());

    // Geometry restore is handled by frameless_->restoreState below.

    // Create the frameless controller early so button connects can
    // reference it during layout setup.
    frameless_ = new FramelessController(this, this);
    connect(frameless_, &FramelessController::contentShouldHide, this, [this]() {
        setContentVisible(false);
    });
    connect(frameless_, &FramelessController::contentShouldShow, this, [this]() {
        setContentVisible(true);
        WindowBlurHelper::enableBlurBehind(this, cfg_.dark, true);
        applyItems(lastRemoteItems_,
                   LocalTodoStore::loadForDate(viewDate_));
    });
    connect(frameless_, &FramelessController::stateChanged, this, [this]() {
        if (persistTimer_) persistTimer_->start();
    });

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(6, 6, 8, 6);
    root->setSpacing(4);

    auto *header = new QHBoxLayout();
    header->setContentsMargins(4, 0, 0, 0);
    header->setSpacing(6);

    titleLabel_ = new QLabel(QStringLiteral("今日待办"));
    QFont f = titleLabel_->font();
    f.setPointSizeF(f.pointSizeF() + 1);
    f.setBold(true);
    titleLabel_->setFont(f);
    // Pin the label to the same height as the 22 px toolbar buttons so the
    // row doesn't grow to the font's full ascent+descent and shift the
    // buttons' visual centre away from the text baseline.
    titleLabel_->setFixedHeight(22);
    header->addWidget(titleLabel_, 0, Qt::AlignVCenter);

    // Date switcher sits right next to the title: ◀ MM/dd ▶.
    viewDate_ = QDate::currentDate();
    {
        prevDayBtn_ = new QToolButton();
        prevDayBtn_->setText(QStringLiteral("◀"));
        prevDayBtn_->setCursor(Qt::PointingHandCursor);
        prevDayBtn_->setFocusPolicy(Qt::NoFocus);
        prevDayBtn_->setFixedSize(16, 22);
        { QFont cf = prevDayBtn_->font(); cf.setPixelSize(11); prevDayBtn_->setFont(cf); }
        prevDayBtn_->setToolTip(QStringLiteral("前一天"));
        connect(prevDayBtn_, &QToolButton::clicked, this, [this]() {
            viewDate_ = viewDate_.addDays(-1);
            updateDateLabel();
            refresh();
        });

        dateLabel_ = new QLabel();
        dateLabel_->setAlignment(Qt::AlignCenter);
        dateLabel_->setCursor(Qt::PointingHandCursor);
        dateLabel_->setToolTip(QStringLiteral("点击回到今天"));
        dateLabel_->setFixedHeight(22);
        dateLabel_->setStyleSheet(QString(
            "color: %1; background: transparent;"
            " font-size: 11px; padding: 0 1px;")
            .arg(cfg_.dark ? "rgba(230,237,245,220)" : "rgba(30,40,55,200)"));
        dateLabel_->installEventFilter(this);
        dateLabel_->setAttribute(Qt::WA_Hover);

        nextDayBtn_ = new QToolButton();
        nextDayBtn_->setText(QStringLiteral("▶"));
        nextDayBtn_->setCursor(Qt::PointingHandCursor);
        nextDayBtn_->setFocusPolicy(Qt::NoFocus);
        nextDayBtn_->setFixedSize(16, 22);
        { QFont cf = nextDayBtn_->font(); cf.setPixelSize(11); nextDayBtn_->setFont(cf); }
        nextDayBtn_->setToolTip(QStringLiteral("后一天"));
        connect(nextDayBtn_, &QToolButton::clicked, this, [this]() {
            viewDate_ = viewDate_.addDays(1);
            updateDateLabel();
            refresh();
        });

        // Tight sub-layout so the chevrons sit right next to the label
        // regardless of the header's own spacing.
        auto *dateNav = new QHBoxLayout();
        dateNav->setContentsMargins(0, 0, 0, 0);
        dateNav->setSpacing(0);
        dateNav->addWidget(prevDayBtn_, 0, Qt::AlignVCenter);
        dateNav->addWidget(dateLabel_, 0, Qt::AlignVCenter);
        dateNav->addWidget(nextDayBtn_, 0, Qt::AlignVCenter);
        header->addSpacing(4);
        header->addLayout(dateNav);
        updateDateLabel();
    }
    header->addStretch();

    badge_ = new CountBadge();
    header->addWidget(badge_, 0, Qt::AlignVCenter);

    openKodboxButton_ = new QToolButton();
    openKodboxButton_->setCursor(Qt::PointingHandCursor);
    openKodboxButton_->setToolTip(QStringLiteral("打开 KodBox 日历"));
    openKodboxButton_->setFixedSize(22, 22);
    {
        const QColor iconClr = cfg_.dark ? QColor("#E6EDF5") : QColor("#2A3342");
        openKodboxButton_->setIcon(IconFactory::calendarIcon(14, iconClr));
    openKodboxButton_->setIconSize(QSize(14, 14));
    // Glass style inherited from the scoped TodoWidget QToolButton rule.
    connect(openKodboxButton_, &QToolButton::clicked, this, [this]() {
        QString url = cfg_.baseUrl;
        while (url.endsWith(QLatin1Char('/'))) url.chop(1);
        if (url.isEmpty()) return;
        url += QStringLiteral("/#project/calendar");
        QDesktopServices::openUrl(QUrl(url));
    });
    header->addWidget(openKodboxButton_, 0, Qt::AlignVCenter);

    minimizeButton_ = new QToolButton();
    minimizeButton_->setCursor(Qt::PointingHandCursor);
    minimizeButton_->setToolTip(QStringLiteral("收起"));
    minimizeButton_->setFixedSize(22, 22);
    minimizeButton_->setIcon(IconFactory::shrinkIcon(14, iconClr));
    minimizeButton_->setIconSize(QSize(14, 14));
    // Glass style inherited from the scoped TodoWidget QToolButton rule.
    connect(minimizeButton_, &QToolButton::clicked,
            frameless_, &FramelessController::toggleMinimized);
    header->addWidget(minimizeButton_, 0, Qt::AlignVCenter);

    // Menu button is constructed here so its slots are wired, but it's
    // added to the BOTTOM status row instead of the top header.
    menuButton_ = new QToolButton();
    menuButton_->setCursor(Qt::PointingHandCursor);
    menuButton_->setToolTip(QStringLiteral("菜单"));
    menuButton_->setFixedSize(22, 22);
    menuButton_->setIcon(IconFactory::menuIcon(14, iconClr));
    } // end icon scope
    menuButton_->setIconSize(QSize(14, 14));
    // Glass style inherited from the scoped TodoWidget QToolButton rule.
    connect(menuButton_, &QToolButton::clicked, this, &TodoWidget::openMenu);

    root->addLayout(header);

    // --- Overdue section (hidden when empty) -------------------------------
    overdueLabel_ = new QLabel(QStringLiteral("逾期"));
    {
        QFont sf = overdueLabel_->font();
        sf.setPointSizeF(sf.pointSizeF() - 1.0);
        sf.setBold(true);
        overdueLabel_->setFont(sf);
        overdueLabel_->setStyleSheet(
            "color: rgba(255, 118, 100, 230); "
            "background: transparent; "
            "padding: 2px 4px 0 4px;");
    }
    overdueLabel_->setVisible(false);
    root->addWidget(overdueLabel_);

    overdueList_ = new QListWidget();
    overdueList_->setSelectionMode(QAbstractItemView::NoSelection);
    overdueList_->setFocusPolicy(Qt::NoFocus);
    overdueList_->setFrameShape(QFrame::NoFrame);
    overdueList_->setAttribute(Qt::WA_TranslucentBackground);
    overdueList_->viewport()->setAutoFillBackground(false);
    overdueList_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    overdueList_->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    overdueList_->setTextElideMode(Qt::ElideRight);
    overdueList_->setUniformItemSizes(false);
    overdueList_->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    overdueList_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    overdueList_->setVisible(false);
    root->addWidget(overdueList_, 0);

    // Red-tinted divider between the overdue section and the main list.
    overdueSeparator_ = new QFrame();
    overdueSeparator_->setFrameShape(QFrame::NoFrame);
    overdueSeparator_->setFixedHeight(1);
    overdueSeparator_->setAttribute(Qt::WA_StyledBackground, true);
    overdueSeparator_->setStyleSheet(cfg_.dark
        ? "background-color: rgba(255, 255, 255, 35);"
        : "background-color: rgba(0, 0, 0, 18);");
    overdueSeparator_->setVisible(false);
    root->addWidget(overdueSeparator_);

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
    separator_->setStyleSheet(cfg_.dark
        ? "background-color: rgba(255,255,255,35);"
        : "background-color: rgba(0,0,0,18);");
    root->addWidget(separator_);

    // --- local section label ---
    localSectionLabel_ = new QLabel(QStringLiteral("本地"));
    {
        QFont sf = localSectionLabel_->font();
        sf.setPointSizeF(sf.pointSizeF() - 1.0);
        sf.setBold(true);
        localSectionLabel_->setFont(sf);
        localSectionLabel_->setStyleSheet(QString(
            "color: %1; background: transparent; padding: 2px 4px 0 4px;")
            .arg(cfg_.dark ? "rgba(143, 183, 226, 220)"
                      : "rgba(40, 100, 170, 200)"));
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
    {
        const bool d = cfg_.dark;
        const QString inputBg   = d ? "rgba(255,255,255,22)" : "rgba(0,0,0,8)";
        const QString inputBgH  = d ? "rgba(255,255,255,32)" : "rgba(0,0,0,14)";
        const QString inputBgF  = d ? "rgba(255,255,255,38)" : "rgba(0,0,0,18)";
        const QString inputBdr  = d ? "#3A4552" : "#C0CDD8";
        const QString inputBdrH = d ? "#4A5665" : "#90A0B0";
        const QString inputFg   = d ? "#E6EDF5" : "#1C2330";
        quickAdd_->setStyleSheet(QString(
            "QLineEdit {"
            "  background-color: %1;"
            "  border: 1px solid %2;"
            "  border-radius: 6px;"
            "  padding: 3px 8px;"
            "  color: %3;"
            "  selection-background-color: #2D7FD3;"
            "}"
            "QLineEdit:hover {"
            "  background-color: %4;"
            "  border: 1px solid %5;"
            "}"
            "QLineEdit:focus {"
            "  background-color: %6;"
            "  border: 1px solid #2D7FD3;"
            "}").arg(inputBg, inputBdr, inputFg, inputBgH, inputBdrH, inputBgF));
        QPalette pal = quickAdd_->palette();
        pal.setColor(QPalette::PlaceholderText,
                     d ? QColor(180, 195, 215, 140) : QColor(100, 115, 135, 160));
        quickAdd_->setPalette(pal);
    }
    connect(quickAdd_, &QLineEdit::returnPressed, this, &TodoWidget::onQuickAdd);

    // AI parse button (DeepSeek) — sits to the right of the quick-add
    // input. Plain Enter keeps using the instant local parser; clicking
    // this (or Ctrl+Enter) sends the text to DeepSeek.
    aiParseBtn_ = new QToolButton();
    aiParseBtn_->setText(QStringLiteral("AI"));
    aiParseBtn_->setCursor(Qt::PointingHandCursor);
    aiParseBtn_->setFocusPolicy(Qt::NoFocus);
    aiParseBtn_->setFixedSize(28, 26);
    aiParseBtn_->setToolTip(QStringLiteral("用 DeepSeek 解析（Ctrl+Enter）"));
    aiParseBtn_->setStyleSheet(
        "QToolButton {"
        "  color: #E6EDF5;"
        "  background-color: rgba(45, 127, 211, 180);"
        "  border: 1px solid rgba(45, 127, 211, 220);"
        "  border-radius: 6px;"
        "  font-weight: 700;"
        "  font-size: 10px;"
        "}"
        "QToolButton:hover { background-color: rgba(58, 140, 224, 220); }"
        "QToolButton:disabled {"
        "  color: rgba(200, 210, 225, 120);"
        "  background-color: rgba(45, 60, 90, 100);"
        "  border: 1px solid rgba(255, 255, 255, 25);"
        "}");
    // Enabled state is set after quickAddSvc_ is created below.
    connect(aiParseBtn_, &QToolButton::clicked, this, [this]() {
        onAiParse();
    });

    {
        auto *quickRow = new QHBoxLayout();
        quickRow->setContentsMargins(0, 0, 0, 0);
        quickRow->setSpacing(6);
        quickRow->addWidget(quickAdd_, 1);
        quickRow->addWidget(aiParseBtn_, 0, Qt::AlignVCenter);
        root->addLayout(quickRow);
    }

    // Ctrl+Enter shortcut: trigger AI parse when focused in the input.
    auto *ctrlEnter = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_Return),
                                    quickAdd_);
    ctrlEnter->setContext(Qt::WidgetShortcut);
    connect(ctrlEnter, &QShortcut::activated, this, &TodoWidget::onAiParse);

    quickAddSvc_ = new QuickAddService(this);
    quickAddSvc_->setDeepSeekKey(cfg_.deepseekApiKey);
    if (aiParseBtn_) aiParseBtn_->setEnabled(quickAddSvc_->hasAi());
    connect(quickAddSvc_, &QuickAddService::added, this,
            [this](const QString &summary) {
        quickAdd_->clear();
        if (!summary.isEmpty()) statusLabel_->setText(summary);
        refresh();
    });
    connect(quickAddSvc_, &QuickAddService::aiStarted, this, [this]() {
        quickAdd_->setEnabled(false);
        if (aiParseBtn_) aiParseBtn_->setEnabled(false);
        statusLabel_->setText(QStringLiteral("AI 解析中…"));
    });
    connect(quickAddSvc_, &QuickAddService::aiFinished, this, [this]() {
        quickAdd_->setEnabled(true);
        if (aiParseBtn_) aiParseBtn_->setEnabled(quickAddSvc_->hasAi());
    });

    // TodoRepository owns the backend, local-file watcher, and data caches.
    // TodoWidget subscribes to dataChanged and renders.
    repo_ = new TodoRepository(this);
    if (backend_) repo_->setBackend(backend_);
    connect(repo_, &TodoRepository::refreshStarted, this, [this]() {
        statusLabel_->setText(QStringLiteral("正在刷新…"));
    });
    connect(repo_, &TodoRepository::refreshError, this,
            [this](const QString &err) {
        statusLabel_->setText(QStringLiteral("错误: ") + err);
    });
    connect(repo_, &TodoRepository::dataChanged, this, [this]() {
        lastRemoteItems_ = repo_->remoteItems();
        applyItems(repo_->remoteItems(), repo_->localItems());
        statusLabel_->setText(QStringLiteral("更新于 ") +
                              QDateTime::currentDateTime().toString("HH:mm:ss"));
        // Feed reminders with today's data.
        if (reminders_) {
            reminders_->updateCandidates(
                repo_->todayRemoteItems(),
                LocalTodoStore::loadForDate(QDate::currentDate()));
        }
    });

    // Bottom row: status text on the left, ≡ menu button on the right.
    {
        auto *bottomRow = new QHBoxLayout();
        bottomRow->setContentsMargins(0, 0, 0, 0);
        bottomRow->setSpacing(6);

        statusLabel_ = new QLabel();
        statusLabel_->setWordWrap(false);
        statusLabel_->setStyleSheet(QString(
            "color: %1; font-size: 10px; padding: 0 2px;")
            .arg(cfg_.dark ? "rgba(255,255,255,140)" : "rgba(0,0,0,100)"));
        bottomRow->addWidget(statusLabel_, 1, Qt::AlignVCenter);

        refreshBtn_ = new QToolButton();
        auto *refreshBtn = refreshBtn_;
        refreshBtn->setCursor(Qt::PointingHandCursor);
        refreshBtn->setToolTip(QStringLiteral("立即刷新"));
        refreshBtn->setFixedSize(22, 22);
        refreshBtn->setText(QStringLiteral("↻"));
        { QFont rf = refreshBtn->font(); rf.setPixelSize(14); refreshBtn->setFont(rf); }
        connect(refreshBtn, &QToolButton::clicked,
                this, &TodoWidget::refresh);
        bottomRow->addWidget(refreshBtn, 0, Qt::AlignVCenter);

        bottomRow->addWidget(menuButton_, 0, Qt::AlignVCenter);
        root->addLayout(bottomRow);
    }

    const bool dark = cfg_.dark;
    const QString fg = dark ? "rgba(240,244,250,230)" : "rgba(25,28,35,230)";
    const QString btnColor = dark ? "rgba(230, 237, 245, 210)" : "rgba(30, 40, 55, 200)";
    const QString hoverBg = dark ? "rgba(255, 255, 255, 28)" : "rgba(0, 0, 0, 14)";
    const QString pressBg = dark ? "rgba(255, 255, 255, 18)" : "rgba(0, 0, 0, 8)";
    const QString itemHover = dark ? "rgba(255,255,255,22)" : "rgba(0,0,0,10)";
    const QString cbBorder = dark ? "#3A4552" : "#C0CDD8";
    const QString cbBorderHover = dark ? "#4A5665" : "#90A0B0";
    const QString cbBg = dark ? "#1C2330" : "rgba(255,255,255,180)";
    const QString cbBgHover = dark ? "#222A38" : "rgba(240,245,250,220)";
    // Scope selectors to TodoWidget so child dialogs (QMessageBox, SettingsDialog)
    // don't inherit the translucent-on-light palette and turn into invisible text.
    setStyleSheet(QString(
        "TodoWidget > QLabel { color: %1; background: transparent; }"
        "TodoWidget QListWidget { background: transparent; color: %1; font-size: 13px; }"
        "TodoWidget QListWidget::item { padding: 0; margin: 1px 0; border-radius: 8px; }"
        "TodoWidget QListWidget::item:hover { background: %2; }"
        // --- Glass toolbar buttons: adapt hover/press to light or dark.
        "TodoWidget QToolButton {"
        "    background: transparent;"
        "    border: none;"
        "    border-radius: 10px;"
        "    padding: 2px;"
        "    color: %3;"
        "}"
        "TodoWidget QToolButton:hover {"
        "    background-color: %4;"
        "}"
        "TodoWidget QToolButton:pressed {"
        "    background-color: %5;"
        "}"
        // --- Checkbox indicator: adapts to light/dark.
        "TodoWidget QCheckBox { background: transparent; spacing: 0; padding: 0; margin: 0; }"
        "TodoWidget QCheckBox::indicator {"
        "    width: 16px; height: 16px;"
        "    border: 1px solid %6;"
        "    border-radius: 3px;"
        "    background-color: %7;"
        "}"
        "TodoWidget QCheckBox::indicator:hover {"
        "    border: 1px solid %8;"
        "    background-color: %9;"
        "}"
    ).arg(fg, itemHover, btnColor, hoverBg, pressBg, cbBorder, cbBg, cbBorderHover, cbBgHover) +
    QStringLiteral(
        "TodoWidget QCheckBox::indicator:checked {"
        "    border: 1px solid #2D7FD3;"
        "    background-color: #2D7FD3;"
        "}"));

    timer_ = new QTimer(this);
    timer_->setInterval(std::max(15, cfg_.refreshSeconds) * 1000);
    connect(timer_, &QTimer::timeout, this, &TodoWidget::refresh);
    timer_->start();

    setupTray();

    // Reminder service — owns the poll timer, notifiedIds, snooze map,
    // and toast lifecycle. TodoWidget just feeds it candidates and
    // reacts to signals.
    reminders_ = new ReminderService(this);
    reminders_->setBaseUrl(cfg_.baseUrl);
    if (backend_) reminders_->setBackend(backend_);
    connect(reminders_, &ReminderService::taskMarkedDone, this, [this]() {
        refresh();
    });
    connect(reminders_, &ReminderService::statusMessage, this,
            [this](const QString &msg) { statusLabel_->setText(msg); });
    connect(reminders_, &ReminderService::bringToFrontRequested, this, [this]() {
        if (frameless_->isMinimized()) frameless_->setMinimized(false);
        if (!isVisible()) show();
        raise();
        activateWindow();
    });

    // frameless_ was created earlier in the constructor so button connects
    // can reference it. Timers and watcher follow.

    // Debounced window-state persistence — fires 800 ms after the last
    // move/resize/dock/minimise change so config.json reflects the latest
    // layout even if the user exits via the taskbar / task manager instead
    // of the explicit 退出 menu.
    persistTimer_ = new QTimer(this);
    persistTimer_->setSingleShot(true);
    persistTimer_->setInterval(800);
    connect(persistTimer_, &QTimer::timeout,
            this, &TodoWidget::saveWindowState);

    // Final safety net: flush state when the event loop is about to quit
    // (covers normal close paths that bypass the 退出 menu).
    connect(qApp, &QCoreApplication::aboutToQuit,
            this, &TodoWidget::saveWindowState);

    rebuildBackend();
    QTimer::singleShot(0, this, &TodoWidget::refresh);

    // Restore edge-dock + minimized state via the controller.
    frameless_->restoreState(
        cfg_.windowGeometry,
        static_cast<FramelessController::DockEdge>(cfg_.dockEdge),
        cfg_.wasMinimized);
}

void TodoWidget::setupTray() {
    if (!QSystemTrayIcon::isSystemTrayAvailable()) return;

    tray_ = new QSystemTrayIcon(this);
    tray_->setIcon(makeAppIconMulti());
    tray_->setToolTip(QStringLiteral("MTodo"));

    const auto bringToFront = [this]() {
        if (frameless_->isMinimized()) frameless_->setMinimized(false);
        if (!isVisible()) show();
        raise();
        activateWindow();
    };

    auto *trayMenu = new QMenu(this);
    trayMenu->setFont(QApplication::font());
    {
        const bool d = cfg_.dark;
        const QString bg  = d ? "rgb(28,34,46)"  : "rgb(245,248,252)";
        const QString bdr = d ? "rgba(255,255,255,35)" : "rgba(0,0,0,20)";
        const QString fg  = d ? "#D6DEE8" : "#1C2330";
        const QString hbg = d ? "rgba(255,255,255,30)" : "rgba(0,0,0,12)";
        const QString hfg = d ? "#FFFFFF" : "#000000";
        const QString sep = d ? "rgba(255,255,255,20)" : "rgba(0,0,0,15)";
        trayMenu->setStyleSheet(QString(
            "QMenu { background-color: %1; border: 1px solid %2;"
            "  padding: 6px 0; color: %3; font-size: 13px; }"
            "QMenu::item { padding: 6px 28px 6px 16px; border-radius: 6px;"
            "  margin: 1px 6px; color: %3; }"
            "QMenu::item:selected { background-color: %4; color: %5; }"
            "QMenu::separator { height: 1px; background: %6; margin: 4px 12px; }"
        ).arg(bg, bdr, fg, hbg, hfg, sep));
    }
#ifdef Q_OS_WIN
    QObject::connect(trayMenu, &QMenu::aboutToShow, trayMenu,
                     [trayMenu]() {
        HWND hwnd = reinterpret_cast<HWND>(trayMenu->winId());
        DWORD pref = 2;
        DwmSetWindowAttribute(hwnd, 33, &pref, sizeof(pref));
        constexpr COLORREF none = 0xFFFFFFFE;
        DwmSetWindowAttribute(hwnd, 34, &none, sizeof(none));
    });
#endif
    trayMenu->addAction(QStringLiteral("显示"), this, bringToFront);
    trayMenu->addAction(QStringLiteral("立即刷新"), this, &TodoWidget::refresh);
    trayMenu->addAction(QStringLiteral("设置…"), this, &TodoWidget::openSettings);
    trayMenu->addAction(QStringLiteral("关于…"), this, [this]() {
        AboutDialog dlg(this);
        dlg.exec();
    });
    trayMenu->addSeparator();
    trayMenu->addAction(QStringLiteral("退出"), this, [this]() {
        quitting_ = true;
        saveWindowState();
        qApp->quit();
    });
    tray_->setContextMenu(trayMenu);

    connect(tray_, &QSystemTrayIcon::messageClicked, this, bringToFront);
    connect(tray_, &QSystemTrayIcon::activated, this,
            [bringToFront](QSystemTrayIcon::ActivationReason reason) {
                if (reason == QSystemTrayIcon::Trigger ||
                    reason == QSystemTrayIcon::DoubleClick) {
                    bringToFront();
                }
            });
    tray_->show();
}

void TodoWidget::saveWindowState() {
    const QRect g = frameless_->expandedGeometry();
    if (g.isValid()) cfg_.windowGeometry = g;
    cfg_.wasMinimized = frameless_->isMinimized();
    cfg_.dockEdge = static_cast<int>(frameless_->dockedEdge());
    QString err;
    cfg_.save(&err);
}

void TodoWidget::rebuildBackend() {
    if (backend_) {
        backend_->deleteLater();
        backend_ = nullptr;
    }
    backend_ = factory_(cfg_);
    if (backend_) backend_->setParent(this);
    if (repo_) repo_->setBackend(backend_);
    if (reminders_) reminders_->setBackend(backend_);
}

void TodoWidget::openMenu() {
    QMenu menu(this);
    applyFrostedMenu(&menu, cfg_.dark);
    menu.addAction(QStringLiteral("立即刷新"), this, &TodoWidget::refresh);
    menu.addAction(QStringLiteral("设置…"), this, &TodoWidget::openSettings);
    menu.addAction(QStringLiteral("关于…"), this, [this]() {
        AboutDialog dlg(this);
        dlg.exec();
    });
    menu.addSeparator();
    menu.addAction(QStringLiteral("退出"), this, [this]() {
        quitting_ = true;
        saveWindowState();
        qApp->quit();
    });
    // Open the menu ABOVE the button (aligning its right edge with the
    // button's right edge) — the button now lives at the bottom-right of
    // the window, so dropping below would fall off the screen.
    const QSize mSize = menu.sizeHint();
    const QPoint pos = menuButton_->mapToGlobal(
        QPoint(menuButton_->width() - mSize.width(), -mSize.height() - 4));
    menu.exec(pos);
}

void TodoWidget::openSettings() {
    SettingsDialog dlg(cfg_, this);
    if (dlg.exec() != QDialog::Accepted) return;
    const Config next = dlg.result();
    const bool autoStartChanged = next.autoStart != cfg_.autoStart;
    const bool localPathChanged = next.localTodoPath != cfg_.localTodoPath;
    cfg_ = next;
    QString err;
    if (!cfg_.save(&err)) {
        QMessageBox::warning(this, "MTodo", err);
        return;
    }
    if (autoStartChanged) {
        Config::applyAutoStart(cfg_.autoStart);
    }
    if (localPathChanged) {
        LocalTodoStore::setOverridePath(cfg_.localTodoPath);
        if (repo_) repo_->resetFileWatcher();
    }
    if (quickAddSvc_) quickAddSvc_->setDeepSeekKey(cfg_.deepseekApiKey);
    if (aiParseBtn_) aiParseBtn_->setEnabled(quickAddSvc_ && quickAddSvc_->hasAi());
    if (reminders_) reminders_->setBaseUrl(cfg_.baseUrl);
    timer_->setInterval(std::max(15, cfg_.refreshSeconds) * 1000);
    rebuildBackend();
    refresh();
}

// updateExpandedMask and screen DPI hook — moved to FramelessController.

void TodoWidget::showEvent(QShowEvent *e) {
    QWidget::showEvent(e);
    frameless_->handleShowEvent();
    if (!blurApplied_) {
        WindowBlurHelper::enableBlurBehind(this, cfg_.dark, /*roundCorners=*/true);
        blurApplied_ = true;
    }
}

void TodoWidget::resizeEvent(QResizeEvent *e) {
    QWidget::resizeEvent(e);
    frameless_->handleResizeEvent(e->size());
    if (!frameless_->isAnimating() && persistTimer_)
        persistTimer_->start();
}

void TodoWidget::moveEvent(QMoveEvent *e) {
    QWidget::moveEvent(e);
    if (!frameless_->isAnimating() && persistTimer_) {
        persistTimer_->start();
    }
}

bool TodoWidget::eventFilter(QObject *watched, QEvent *e) {
    // Clicking the date label jumps back to today.
    if (watched == dateLabel_ && e->type() == QEvent::MouseButtonRelease) {
        if (viewDate_ != QDate::currentDate()) {
            viewDate_ = QDate::currentDate();
            updateDateLabel();
            refresh();
        }
        return true;
    }
    return QWidget::eventFilter(watched, e);
}

void TodoWidget::updateDateLabel() {
    if (!dateLabel_) return;
    const QDate today = QDate::currentDate();
    const qint64 diff = today.daysTo(viewDate_);
    QString prefix;
    if (diff == 0)       prefix = QStringLiteral("今天 ");
    else if (diff == -1) prefix = QStringLiteral("昨天 ");
    else if (diff == 1)  prefix = QStringLiteral("明天 ");
    dateLabel_->setText(prefix + viewDate_.toString("MM/dd"));
    // Subtle accent when looking at a non-today day.
    QString dateColor;
    if (cfg_.dark) {
        dateColor = diff == 0 ? QStringLiteral("rgba(230,237,245,220)")
                              : QStringLiteral("rgba(143,183,226,230)");
    } else {
        dateColor = diff == 0 ? QStringLiteral("rgba(30,40,55,200)")
                              : QStringLiteral("rgba(40,100,170,210)");
    }
    dateLabel_->setStyleSheet(QString(
        "color: %1; background: transparent; font-size: 11px; padding: 0 6px;")
        .arg(dateColor));
}

void TodoWidget::hideEvent(QHideEvent *e) {
    QWidget::hideEvent(e);
    if (quitting_ || QCoreApplication::closingDown()) return;
    QTimer::singleShot(0, this, [this] { show(); raise(); });
}

void TodoWidget::closeEvent(QCloseEvent *e) {
    if (quitting_ || QCoreApplication::closingDown()) {
        e->accept();
        return;
    }
    e->ignore();
}

void TodoWidget::mousePressEvent(QMouseEvent *e) {
    frameless_->handleMousePress(e);
    QWidget::mousePressEvent(e);
}

void TodoWidget::mouseMoveEvent(QMouseEvent *e) {
    frameless_->handleMouseMove(e);
    QWidget::mouseMoveEvent(e);
}

void TodoWidget::mouseReleaseEvent(QMouseEvent *e) {
    frameless_->handleMouseRelease(e);
    QWidget::mouseReleaseEvent(e);
}

void TodoWidget::mouseDoubleClickEvent(QMouseEvent *e) {
    if (frameless_->handleDoubleClick(e)) return;
    QWidget::mouseDoubleClickEvent(e);
}

bool TodoWidget::nativeEvent(const QByteArray &eventType, void *message, qintptr *result) {
    if (frameless_->handleNativeEvent(eventType, message, result))
        return true;
    return QWidget::nativeEvent(eventType, message, result);
}

QColor TodoWidget::badgeColor() const {
    if (count_ == 0) return QColor(120, 128, 140, 220);
    if (topPriority_ <= 2) return QColor(235, 64, 52, 235);
    if (topPriority_ <= 5) return QColor(245, 158, 11, 235);
    return QColor(34, 170, 90, 235);
}

void TodoWidget::paintPill(QPainter &p) {
    const bool opaque = WindowBlurHelper::useOpaqueFallback();
    const qreal radius = 8.0;
    const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);

    // Body — higher alpha than the big window so the pill pops on dark bgs.
    QPainterPath body;
    body.addRoundedRect(r, radius, radius);
    p.fillPath(body, SurfacePainter::bodyColor(cfg_.dark, opaque, 150, 232));

    // Priority-colored disc with the count.
    const qreal pad = 5.0;
    const qreal disc = rect().height() - pad * 2.0;
    const QRectF discRect(r.left() + pad, r.top() + pad, disc, disc);
    p.setBrush(badgeColor());
    p.setPen(Qt::NoPen);
    p.drawEllipse(discRect);
    {
        QFont nf = font();
        nf.setBold(true);
        nf.setPointSizeF(disc * 0.46);
        p.setFont(nf);
        p.setPen(QColor(255, 255, 255, 250));
        const QString text = QString::number(count_);
        const QFontMetricsF fm(nf);
        const QRectF tight = fm.tightBoundingRect(text);
        const qreal x = discRect.center().x() - tight.width() / 2.0 - tight.left();
        const qreal y = discRect.center().y() - tight.height() / 2.0 - tight.top();
        p.drawText(QPointF(x, y), text);
    }

    // 2×2 caption: "今日 / 待办" or "今日 / 逾期 N".
    {
        QFont cf = font();
        cf.setBold(true);
        cf.setPointSizeF(font().pointSizeF() - 0.5);
        p.setFont(cf);
        const qreal textLeft = discRect.right() + 6;
        const QRectF textRect(textLeft, r.top() + 2,
                              r.right() - textLeft - 8, r.height() - 4);

        const QFontMetricsF cfm(cf);
        const QString topText = QStringLiteral("今日");
        const QRectF topTight = cfm.tightBoundingRect(topText);
        const qreal lineGap = 8.0;
        const qreal totalH = topTight.height() + lineGap + topTight.height();
        const qreal startY = textRect.center().y() - totalH / 2.0;

        const QColor captionColor = cfg_.dark ? QColor(240, 244, 250, 240)
                                              : QColor(25, 30, 42, 230);
        p.setPen(captionColor);
        p.drawText(QPointF(
            textRect.center().x() - topTight.width() / 2.0 - topTight.left(),
            startY - topTight.top()), topText);

        const qreal botBaseY = startY + topTight.height() + lineGap;

        if (overdueCount_ > 0) {
            const QString label = QStringLiteral("逾期 ");
            const QString num = QString::number(overdueCount_);
            const qreal totalW = cfm.horizontalAdvance(label) +
                                 cfm.horizontalAdvance(num);
            const qreal sx = textRect.center().x() - totalW / 2.0;
            const qreal sy = botBaseY - cfm.tightBoundingRect(label).top();

            p.setPen(QColor(210, 60, 45, 200));
            p.drawText(QPointF(sx, sy), label);

            QFont numFont = cf;
            numFont.setPointSizeF(cf.pointSizeF() + 1.0);
            p.setFont(numFont);
            p.setPen(QColor(210, 60, 45, 255));
            p.drawText(QPointF(sx + cfm.horizontalAdvance(label), sy), num);
            p.setFont(cf);
        } else {
            const QString botText = QStringLiteral("待办");
            const QRectF botTight = cfm.tightBoundingRect(botText);
            p.setPen(captionColor);
            p.drawText(QPointF(
                textRect.center().x() - botTight.width() / 2.0 - botTight.left(),
                botBaseY - botTight.top()), botText);
        }
    }

    // Luminous edge — brighter than the big window's for dark bgs.
    QPen edge(SurfacePainter::edgeColor(cfg_.dark, opaque, 90));
    edge.setWidthF(1.5);
    p.setPen(edge);
    p.setBrush(Qt::NoBrush);
    p.drawPath(body);
}

void TodoWidget::paintEvent(QPaintEvent *e) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const bool opaqueFallback = WindowBlurHelper::useOpaqueFallback();

    // 1. Clear every pixel to true transparent so the square corners outside
    //    our rounded shape don't show any residual/stale layer. Combined with
    //    DWM corner rounding (DWMWCP_ROUND set in WindowBlurHelper) this makes
    //    the 4 corners fully clip the acrylic blur and anything behind.
    p.setCompositionMode(QPainter::CompositionMode_Clear);
    p.fillRect(rect(), Qt::transparent);
    p.setCompositionMode(QPainter::CompositionMode_SourceOver);

    if (frameless_->isMinimized() && !frameless_->isAnimating()) {
        paintPill(p);
        QWidget::paintEvent(e);
        return;
    }

    // Animation-only path: just the rounded body, no content.
    if (frameless_->isAnimating()) {
        const qreal animR = qMin<qreal>(8.0, rect().height() / 2.0);
        const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        QPainterPath body;
        body.addRoundedRect(r, animR, animR);
        p.fillPath(body, SurfacePainter::bodyColor(cfg_.dark, opaqueFallback, 90, 232));
        QPen edge(SurfacePainter::edgeColor(cfg_.dark, opaqueFallback, 45));
        edge.setWidth(1);
        p.setPen(edge);
        p.setBrush(Qt::NoBrush);
        p.drawPath(body);
        QWidget::paintEvent(e);
        return;
    }

    // Normal big window: paint radius 8 matches DWM's DWMWCP_ROUND.
    SurfacePainter::paintPanel(p, QRectF(rect()), 8.0, cfg_.dark,
                               /*bodyAlpha=*/28, /*edgeAlpha=*/40);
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
                repo_->removeLocal(id);
            };
        }

        auto *row = makeTodoRow(t, cfg_.dark, std::move(onDelete));

        // Remote rows: double-click opens the task's page in the default
        // browser. Local rows intentionally have no double-click action.
        if (!isLocal) {
            const QString base = cfg_.baseUrl;
            const QString projId = t.projectId;
            const QString taskId = t.id;
            row->onDoubleClick = [base, projId, taskId]() {
                QString url = base;
                while (url.endsWith(QLatin1Char('/'))) url.chop(1);
                if (!projId.isEmpty() && !taskId.isEmpty()) {
                    url += QStringLiteral("/#project/%1&id=%2").arg(projId, taskId);
                }
                QDesktopServices::openUrl(QUrl(url));
            };
        }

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
            // Both local and remote route through the repository. It
            // handles the backend call / local-store write and eagerly
            // purges the cache on success; the revert lambda catches
            // failures for the UI.
            connect(cb, &QCheckBox::toggled, this,
                    [this, id, isLocal, revert](bool checked) {
                if (!isLocal) {
                    statusLabel_->setText(QStringLiteral("正在更新…"));
                }
                repo_->setDone(id, isLocal, checked,
                    [this, revert, checked](bool ok, const QString &err) {
                        if (!ok) {
                            revert(checked);
                            statusLabel_->setText(
                                QStringLiteral("更新失败: ") + err);
                        } else {
                            statusLabel_->setText(checked
                                ? QStringLiteral("已标记为完成")
                                : QStringLiteral("已恢复为未完成"));
                            QTimer::singleShot(300, this,
                                               &TodoWidget::refresh);
                        }
                    });
            });
        }

        auto *li = new QListWidgetItem();
        // Local items without a specific time stay compact; everything
        // else (remote rows and timed local rows) uses the two-line row.
        const bool twoLine = !t.local || t.hasSpecificTime;
        li->setSizeHint(QSize(0, twoLine ? 38 : 26));
        list->addItem(li);
        list->setItemWidget(li, row);
    }
}

void TodoWidget::applyItems(const QList<TodoItem> &remoteItems,
                            const QList<TodoItem> &localItems) {
    lastRemoteItems_ = remoteItems;
    topPriority_ = 9;

    // Split backend items into overdue and in-range. "Overdue" is defined
    // relative to TODAY (not the viewed date): a task is only overdue if
    // its deadline has actually passed. Today's still-running tasks are
    // never overdue, even when the user is viewing 明天 — and the bucket
    // stays stable as the user pages through days, so items don't
    // flip-flop between sections.
    const QDate today = QDate::currentDate();
    QList<TodoItem> overdue;
    QList<TodoItem> inRange;
    for (const auto &t : remoteItems) {
        const QDate endD = t.endTime.isValid() ? t.endTime.date() :
                           (t.startTime.isValid() ? t.startTime.date() : QDate());
        const QDate startD = t.startTime.isValid() ? t.startTime.date() : endD;
        const bool overlapsView = startD.isValid() && endD.isValid() &&
                                  viewDate_ >= startD && viewDate_ <= endD;
        if (overlapsView) {
            inRange.append(t);
        } else if (endD.isValid() && endD < today) {
            overdue.append(t);
        }
    }

    // Local overdue items stay in the local section (prepended before
    // today's locals) rather than mixing into the remote overdue area —
    // keeps the two data sources visually separated.
    QList<TodoItem> mergedLocal;
    if (repo_) mergedLocal = repo_->localOverdueItems();
    mergedLocal.append(localItems);

    // Badge count: only UNFINISHED items contribute. Backend items are
    // already filtered to undone; local items may include done ones.
    int unfinishedLocal = 0;
    for (const auto &t : mergedLocal) if (!t.done) ++unfinishedLocal;
    count_ = inRange.size() + overdue.size() + unfinishedLocal;

    // --- Overdue section --------------------------------------------------
    populateList(overdueList_, overdue);
    overdueCount_ = overdue.size();
    const bool showOverdue = overdueCount_ > 0;
    overdueLabel_->setText(
        showOverdue ? QStringLiteral("逾期 %1").arg(overdueCount_)
                    : QStringLiteral("逾期"));

    // Cap the overdue list at ~3 rows of remote height (~38 px each), the
    // excess scrolls so it can never push the main list off-screen.
    const int kOverdueCapPx = 38 * 3 + 4;
    const int overdueH = showOverdue
                             ? qMin(kOverdueCapPx, overdueCount_ * 38 + 4)
                             : 0;
    overdueList_->setMinimumHeight(0);
    overdueList_->setMaximumHeight(overdueH);

    // Visibility is only applied when the big-window chrome is actually
    // on-screen. Otherwise the minimized-mode pill briefly shows the
    // overdue list between the constructor's initial paint and the
    // setContentVisible(false) that enters pill mode.
    const bool chromeVisible = !frameless_->isMinimized() && !frameless_->isAnimating();
    if (chromeVisible) {
        overdueLabel_->setVisible(showOverdue);
        overdueList_->setVisible(showOverdue);
        overdueSeparator_->setVisible(showOverdue);
    }

    // --- In-range (viewed day) section ------------------------------------
    populateList(list_, inRange);
    if (inRange.isEmpty()) {
        const QDate today = QDate::currentDate();
        QString empty;
        if (viewDate_ == today)       empty = QStringLiteral("今天没有待办 ✓");
        else if (viewDate_ < today)   empty = QStringLiteral("这一天没有待办");
        else                          empty = QStringLiteral("这一天暂无安排");
        auto *li = new QListWidgetItem(empty);
        li->setForeground(QColor(180, 200, 180));
        li->setTextAlignment(Qt::AlignCenter);
        li->setSizeHint(QSize(0, 46));
        list_->addItem(li);
    }

    // --- Local section ----------------------------------------------------
    populateList(localList_, mergedLocal);
    // Height depends on the per-row sizeHint chosen in populateList:
    // 26 px for compact local rows, 38 px for timed/overdue (two-line) ones.
    int localContentH = 4;
    for (const auto &t : mergedLocal) {
        localContentH += (t.hasSpecificTime ? 38 : 26);
    }
    const int kLocalCapPx = 28 * 5 + 4;
    const int localRows = mergedLocal.size();
    const int preferredH = localRows == 0 ? 0 : qMin(kLocalCapPx, localContentH);
    localList_->setMinimumHeight(0);
    localList_->setMaximumHeight(preferredH);
    if (chromeVisible) {
        localList_->setVisible(localRows > 0);
    }

    badge_->setState(count_, badgeColor());
    // Reminder feeding is handled in the repo_->dataChanged handler.
    update();
}

// checkDueReminders — moved to ReminderService.

void TodoWidget::onQuickAdd() {
    const QString text = quickAdd_->text().trimmed();
    if (text.isEmpty()) return;
    quickAddSvc_->addLocal(text, QDate::currentDate());
}

void TodoWidget::onAiParse() {
    const QString text = quickAdd_->text().trimmed();
    if (text.isEmpty()) return;
    if (!quickAddSvc_->hasAi()) {
        statusLabel_->setText(QStringLiteral("未配置 DeepSeek Key，请先到设置中填写"));
        return;
    }
    quickAddSvc_->addWithAi(text, QDate::currentDate());
}

// toggleMinimized, snapToEdges, dockedMiniRect, checkAutoHide — all moved
// to FramelessController.

void TodoWidget::setContentVisible(bool visible) {
    if (titleLabel_) titleLabel_->setVisible(visible);
    if (openKodboxButton_) openKodboxButton_->setVisible(visible);
    if (minimizeButton_) minimizeButton_->setVisible(visible);
    if (menuButton_) menuButton_->setVisible(visible);
    if (badge_) badge_->setVisible(visible);
    if (dateLabel_) dateLabel_->setVisible(visible);
    if (prevDayBtn_) prevDayBtn_->setVisible(visible);
    if (nextDayBtn_) nextDayBtn_->setVisible(visible);

    // Overdue section respects the latest cached count so that restoring
    // from the mini pill brings it back correctly without waiting for the
    // next refresh to re-materialise the widgets.
    const bool showOverdue = visible && overdueCount_ > 0;
    if (overdueLabel_) overdueLabel_->setVisible(showOverdue);
    if (overdueList_) overdueList_->setVisible(showOverdue);
    if (overdueSeparator_) overdueSeparator_->setVisible(showOverdue);

    if (list_) list_->setVisible(visible);
    if (separator_) separator_->setVisible(visible);
    if (localSectionLabel_) localSectionLabel_->setVisible(visible);
    if (quickAdd_) quickAdd_->setVisible(visible);
    if (aiParseBtn_) aiParseBtn_->setVisible(visible);
    if (refreshBtn_) refreshBtn_->setVisible(visible);
    if (statusLabel_) statusLabel_->setVisible(visible);
    if (localList_) {
        if (!visible) {
            localListWasVisible_ = localList_->isVisible();
            localList_->setVisible(false);
        } else {
            localList_->setVisible(localListWasVisible_);
        }
    }
}

// setMinimizedMode — moved to FramelessController::setMinimized.

void TodoWidget::refresh() {
    if (!viewDate_.isValid()) viewDate_ = QDate::currentDate();
    repo_->setViewDate(viewDate_);
    repo_->refresh();
}
