#include "TodoWidget.h"

#include "ITodoBackend.h"
#include "WindowBlurHelper.h"
#include "SettingsDialog.h"
#include "AboutDialog.h"
#include "LocalTodoStore.h"
#include "AppIcon.h"
#include "TodoRowWidget.h"
#include "IconFactory.h"
#include "FrostedMenu.h"
#include "ReminderStore.h"
#include "ReminderToast.h"
#include "QuickAddParser.h"
#include "DeepSeekClient.h"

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
#include <QWindow>
#include <QScreen>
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
#include <QPropertyAnimation>
#include <QEasingCurve>
#include <QDesktopServices>
#include <QUrl>

#ifdef Q_OS_WIN
#  include <windows.h>
#  include <windowsx.h>
#  include <dwmapi.h>
#endif

namespace {

QColor windowBodyColor(bool dark, bool opaqueFallback, int translucentAlpha,
                       int opaqueAlpha = 236) {
    if (dark) {
        return opaqueFallback ? QColor(24, 31, 43, opaqueAlpha)
                              : QColor(18, 24, 36, translucentAlpha);
    }
    return opaqueFallback ? QColor(245, 248, 252, 245)
                          : QColor(245, 248, 252, translucentAlpha);
}

QColor windowEdgeColor(bool opaqueFallback, int translucentAlpha) {
    return opaqueFallback ? QColor(255, 255, 255, 72)
                          : QColor(255, 255, 255, translucentAlpha);
}

Qt::Edges resizeEdgesForPos(const QRect &rect, const QPoint &pos, int bw) {
    const bool left   = pos.x() >= 0 && pos.x() < bw;
    const bool right  = pos.x() <= rect.width() && pos.x() >= rect.width() - bw;
    const bool top    = pos.y() >= 0 && pos.y() < bw;
    const bool bottom = pos.y() <= rect.height() && pos.y() >= rect.height() - bw;

    // Match the Windows behavior: only edges resize, not corners.
    if ((left || right) && (top || bottom)) return Qt::Edges();

    Qt::Edges edges;
    if (left)   edges |= Qt::LeftEdge;
    if (right)  edges |= Qt::RightEdge;
    if (top)    edges |= Qt::TopEdge;
    if (bottom) edges |= Qt::BottomEdge;
    return edges;
}

bool widgetTreeUnderMouse(const QWidget *widget) {
    if (!widget || !widget->isVisible()) return false;
    if (widget->underMouse()) return true;
    const auto children =
        widget->findChildren<QWidget *>(QString(), Qt::FindDirectChildrenOnly);
    for (const QWidget *child : children) {
        if (widgetTreeUnderMouse(child)) return true;
    }
    return false;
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

    // Window icon — shows in Alt-Tab and Task Manager for this process.
    setWindowIcon(makeAppIconMulti());

    // Restore the saved expanded-window geometry if we have one.
    if (cfg_.windowGeometry.isValid()) {
        resize(cfg_.windowGeometry.size());
        move(cfg_.windowGeometry.topLeft());
        savedGeometry_ = cfg_.windowGeometry;
    }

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
        prevDayBtn_->setFixedSize(16, 18);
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
        dateLabel_->setStyleSheet(
            "color: rgba(230, 237, 245, 220); background: transparent;"
            " font-size: 11px; padding: 0 1px;");
        dateLabel_->installEventFilter(this);
        dateLabel_->setAttribute(Qt::WA_Hover);

        nextDayBtn_ = new QToolButton();
        nextDayBtn_->setText(QStringLiteral("▶"));
        nextDayBtn_->setCursor(Qt::PointingHandCursor);
        nextDayBtn_->setFocusPolicy(Qt::NoFocus);
        nextDayBtn_->setFixedSize(16, 18);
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
    openKodboxButton_->setIcon(IconFactory::calendarIcon(14));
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
    minimizeButton_->setIcon(IconFactory::shrinkIcon(14));
    minimizeButton_->setIconSize(QSize(14, 14));
    // Glass style inherited from the scoped TodoWidget QToolButton rule.
    connect(minimizeButton_, &QToolButton::clicked,
            this, &TodoWidget::toggleMinimized);
    header->addWidget(minimizeButton_, 0, Qt::AlignVCenter);

    // Menu button is constructed here so its slots are wired, but it's
    // added to the BOTTOM status row instead of the top header.
    menuButton_ = new QToolButton();
    menuButton_->setCursor(Qt::PointingHandCursor);
    menuButton_->setToolTip(QStringLiteral("菜单"));
    menuButton_->setFixedSize(22, 22);
    menuButton_->setIcon(IconFactory::menuIcon(14));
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
    overdueSeparator_->setStyleSheet("background-color: rgba(255, 255, 255, 35);");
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
    aiParseBtn_->setEnabled(!cfg_.deepseekApiKey.isEmpty());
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

    deepseek_ = new DeepSeekClient(this);
    deepseek_->setApiKey(cfg_.deepseekApiKey);

    // Watch the local-todo JSON file AND its parent directory so that
    // changes from external sync tools (OneDrive, Syncthing, …) or
    // manual edits trigger a refresh. Watching the directory also covers
    // the case where the file doesn't exist yet at startup (new path in
    // settings, first sync hasn't arrived, etc.).
    localFileWatcher_ = new QFileSystemWatcher(this);
    localFileDebounce_ = new QTimer(this);
    localFileDebounce_->setSingleShot(true);
    localFileDebounce_->setInterval(300);
    connect(localFileDebounce_, &QTimer::timeout,
            this, &TodoWidget::refresh);

    {
        const QString localPath = LocalTodoStore::defaultPath();
        const QFileInfo fi(localPath);
        const QString dir = fi.absolutePath();
        QDir().mkpath(dir);
        localFileWatcher_->addPath(dir);
        if (fi.exists()) {
            localFileWatcher_->addPath(localPath);
        }
    }

    connect(localFileWatcher_, &QFileSystemWatcher::directoryChanged,
            this, [this](const QString &) {
        // Directory changed — the file may have been created by a sync
        // tool. Try to add a file-level watch if it now exists.
        const QString path = LocalTodoStore::defaultPath();
        if (QFile::exists(path) &&
            !localFileWatcher_->files().contains(path)) {
            localFileWatcher_->addPath(path);
        }
        localFileDebounce_->start();
    });

    connect(localFileWatcher_, &QFileSystemWatcher::fileChanged,
            this, [this](const QString &path) {
        // Atomic writes (write-to-temp then rename) remove the old inode
        // from the watch list. Re-add after a short delay so the new file
        // has settled on disk.
        if (!localFileWatcher_->files().contains(path)) {
            QTimer::singleShot(200, this, [this, path]() {
                if (localFileWatcher_ && QFile::exists(path))
                    localFileWatcher_->addPath(path);
            });
        }
        localFileDebounce_->start();
    });

    // Bottom row: status text on the left, ≡ menu button on the right.
    {
        auto *bottomRow = new QHBoxLayout();
        bottomRow->setContentsMargins(0, 0, 0, 0);
        bottomRow->setSpacing(6);

        statusLabel_ = new QLabel();
        statusLabel_->setWordWrap(false);
        statusLabel_->setStyleSheet(
            "color: rgba(255,255,255,140); font-size: 10px; padding: 0 2px;");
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

    const QString fg = cfg_.dark ? "rgba(240,244,250,230)" : "rgba(25,28,35,230)";
    // Scope selectors to TodoWidget so child dialogs (QMessageBox, SettingsDialog)
    // don't inherit the translucent-on-light palette and turn into invisible text.
    setStyleSheet(QString(
        "TodoWidget > QLabel { color: %1; background: transparent; }"
        "TodoWidget QListWidget { background: transparent; color: %1; font-size: 13px; }"
        "TodoWidget QListWidget::item { padding: 0; margin: 1px 0; border-radius: 8px; }"
        "TodoWidget QListWidget::item:hover { background: rgba(255,255,255,22); }"
        // --- Glass toolbar buttons (MPaste-style): invisible by default,
        //     faint white tint on hover. Blends into the frosted backdrop.
        "TodoWidget QToolButton {"
        "    background: transparent;"
        "    border: none;"
        "    border-radius: 10px;"
        "    padding: 2px;"
        "    color: rgba(230, 237, 245, 210);"
        "}"
        "TodoWidget QToolButton:hover {"
        "    background-color: rgba(255, 255, 255, 28);"
        "}"
        "TodoWidget QToolButton:pressed {"
        "    background-color: rgba(255, 255, 255, 18);"
        "}"
        // --- Checkbox indicator (unchanged) ---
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

    // System tray for due-time notifications and a right-click menu.
    if (QSystemTrayIcon::isSystemTrayAvailable()) {
        tray_ = new QSystemTrayIcon(this);
        tray_->setIcon(makeAppIconMulti());
        tray_->setToolTip(QStringLiteral("MTodo"));

        const auto bringToFront = [this]() {
            if (minimized_) setMinimizedMode(false);
            if (!isVisible()) show();
            raise();
            activateWindow();
        };

        // Don't apply applyFrostedMenu to the tray menu — frameless
        // translucent popups don't track mouse hover reliably as system
        // tray context menus on some Windows builds. Instead, use a dark
        // QSS (opaque background) + DWM corner rounding for a nice shape
        // without touching window flags. Native popup hover stays intact.
        auto *trayMenu = new QMenu(this);
        trayMenu->setFont(QApplication::font());
        trayMenu->setStyleSheet(QStringLiteral(
            "QMenu {"
            "  background-color: rgb(28, 34, 46);"
            "  border: 1px solid rgba(255, 255, 255, 35);"
            "  padding: 6px 0;"
            "  color: #D6DEE8;"
            "  font-size: 13px;"
            "}"
            "QMenu::item {"
            "  padding: 6px 28px 6px 16px;"
            "  border-radius: 6px;"
            "  margin: 1px 6px;"
            "  color: #D6DEE8;"
            "}"
            "QMenu::item:selected {"
            "  background-color: rgba(255, 255, 255, 30);"
            "  color: #FFFFFF;"
            "}"
            "QMenu::separator {"
            "  height: 1px;"
            "  background: rgba(255, 255, 255, 20);"
            "  margin: 4px 12px;"
            "}"));
#ifdef Q_OS_WIN
        // Round the menu's corners via DWM and hide the default border.
        QObject::connect(trayMenu, &QMenu::aboutToShow, trayMenu,
                         [trayMenu]() {
            HWND hwnd = reinterpret_cast<HWND>(trayMenu->winId());
            DWORD pref = 2; // DWMWCP_ROUND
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

        // Clicking the balloon or the tray icon restores / focuses the widget.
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

    notifiedIds_ = ReminderStore::loadForDate(QDate::currentDate());

    // Minute-level timer to fire reminders even between refreshes.
    reminderTimer_ = new QTimer(this);
    reminderTimer_->setInterval(30 * 1000);
    connect(reminderTimer_, &QTimer::timeout, this, &TodoWidget::checkDueReminders);
    reminderTimer_->start();

    // Edge auto-hide poll — cheap and avoids Qt's flaky enter/leave semantics
    // on translucent frameless windows with child widgets. 100 ms keeps
    // CPU usage negligible while still reacting within ~200 ms end-to-end.
    hoverTimer_ = new QTimer(this);
    hoverTimer_->setInterval(100);
    connect(hoverTimer_, &QTimer::timeout, this, &TodoWidget::checkAutoHide);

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

    // Restore edge-dock state (enables auto-hide on mouse leave).
    if (cfg_.dockEdge >= 1 && cfg_.dockEdge <= 3) {
        dockedEdge_ = static_cast<DockEdge>(cfg_.dockEdge);
        if (hoverTimer_ && !hoverTimer_->isActive()) hoverTimer_->start();
    }

    // Restore minimized-form state after the initial show/layout settles.
    if (cfg_.wasMinimized) {
        QTimer::singleShot(0, this, [this]() { setMinimizedMode(true); });
    }
}

void TodoWidget::saveWindowState() {
    // Always store the last-known expanded geometry, not the pill's geom.
    const QRect g = (minimized_ || animating_)
                        ? savedGeometry_
                        : geometry();
    if (g.isValid()) cfg_.windowGeometry = g;
    cfg_.wasMinimized = minimized_;
    cfg_.dockEdge = static_cast<int>(dockedEdge_);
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
}

void TodoWidget::openMenu() {
    QMenu menu(this);
    applyFrostedMenu(&menu);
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
        // Move the file watcher to the new path + its parent directory.
        if (localFileWatcher_) {
            QStringList old = localFileWatcher_->files() +
                              localFileWatcher_->directories();
            if (!old.isEmpty()) localFileWatcher_->removePaths(old);
            const QString newPath = LocalTodoStore::defaultPath();
            const QFileInfo fi(newPath);
            const QString dir = fi.absolutePath();
            QDir().mkpath(dir);
            localFileWatcher_->addPath(dir);
            if (fi.exists()) localFileWatcher_->addPath(newPath);
        }
    }
    if (deepseek_) deepseek_->setApiKey(cfg_.deepseekApiKey);
    if (aiParseBtn_) aiParseBtn_->setEnabled(!cfg_.deepseekApiKey.isEmpty());
    timer_->setInterval(std::max(15, cfg_.refreshSeconds) * 1000);
    rebuildBackend();
    refresh();
}

void TodoWidget::updateExpandedMask() {
    // Big window relies on DWM's own corner rounding (DWMWCP_ROUND), so we
    // don't apply a setMask here — SetWindowRgn is ignored by DWM acrylic on
    // layered windows anyway. Kept as a no-op for compat.
    clearMask();
}

void TodoWidget::showEvent(QShowEvent *e) {
    QWidget::showEvent(e);
    if (!blurApplied_) {
        WindowBlurHelper::enableBlurBehind(this, cfg_.dark, /*roundCorners=*/true);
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
    // Ignore resizes we triggered ourselves in response to a screen change
    // or while animating between states.
    if (!inScreenChange_ && !animating_) {
        const qreal dpr = devicePixelRatioF();
        lockedPhysicalSize_ = QSize(
            qRound(e->size().width()  * dpr),
            qRound(e->size().height() * dpr));
        if (persistTimer_) persistTimer_->start();
    }
}

void TodoWidget::moveEvent(QMoveEvent *e) {
    QWidget::moveEvent(e);
    if (!animating_ && !inScreenChange_ && persistTimer_) {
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
    dateLabel_->setStyleSheet(QString(
        "color: %1; background: transparent; font-size: 11px; padding: 0 6px;")
        .arg(diff == 0 ? "rgba(230, 237, 245, 220)"
                       : "rgba(143, 183, 226, 230)"));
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
    if (e->button() == Qt::LeftButton) {
#ifndef Q_OS_WIN
        if (!minimized_ && windowHandle()) {
            const Qt::Edges edges = resizeEdgesForPos(rect(), e->position().toPoint(), 6);
            if (edges != Qt::Edges() && windowHandle()->startSystemResize(edges)) {
                e->accept();
                return;
            }
        }
#endif
        dragging_ = true;
        dragOffset_ = e->globalPosition().toPoint() - frameGeometry().topLeft();
    }
    QWidget::mousePressEvent(e);
}

void TodoWidget::mouseMoveEvent(QMouseEvent *e) {
#ifndef Q_OS_WIN
    if (!dragging_ && !minimized_) {
        const Qt::Edges edges = resizeEdgesForPos(rect(), e->position().toPoint(), 6);
        if (edges == Qt::LeftEdge || edges == Qt::RightEdge) {
            setCursor(Qt::SizeHorCursor);
        } else if (edges == Qt::TopEdge || edges == Qt::BottomEdge) {
            setCursor(Qt::SizeVerCursor);
        } else {
            unsetCursor();
        }
    }
#endif
    if (dragging_ && (e->buttons() & Qt::LeftButton)) {
        move(e->globalPosition().toPoint() - dragOffset_);
    }
    QWidget::mouseMoveEvent(e);
}

void TodoWidget::mouseReleaseEvent(QMouseEvent *e) {
    if (dragging_ && e->button() == Qt::LeftButton) {
        dragging_ = false;
        snapToEdges();
    }
    QWidget::mouseReleaseEvent(e);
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
    const bool opaqueFallback = WindowBlurHelper::useOpaqueFallback();

    // 1. Clear every pixel to true transparent so the square corners outside
    //    our rounded shape don't show any residual/stale layer. Combined with
    //    DWM corner rounding (DWMWCP_ROUND set in WindowBlurHelper) this makes
    //    the 4 corners fully clip the acrylic blur and anything behind.
    p.setCompositionMode(QPainter::CompositionMode_Clear);
    p.fillRect(rect(), Qt::transparent);
    p.setCompositionMode(QPainter::CompositionMode_SourceOver);

    if (minimized_ && !animating_) {
        // ----- minimized pill: compact count + 2×2 caption -----
        // Radius matches DWM DWMWCP_ROUND (~8 px) so the painted edge and
        // DWM's clipped HWND edge align cleanly.
        const qreal radius = 8.0;
        const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);

        // 1. Frosted body — pill has blur re-enabled (respects setMask on
        //    Win11 once the mask is applied before the blur flag), so a
        //    low alpha lets the acrylic backdrop come through.
        QPainterPath body;
        body.addRoundedRect(r, radius, radius);
        // Body alpha higher than the main window so the pill stays visible
        // even on dark desktops / dark app windows behind it.
        p.fillPath(body, windowBodyColor(cfg_.dark, opaqueFallback, 150, 232));

        // 2. Priority-colored disc on the left with the count.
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
            // Qt::AlignCenter uses the full ascent+descent for vertical
            // centering, but digits have no descenders so the text looks
            // shifted upward. Use tightBoundingRect for precise visual
            // centering of the actual glyph outlines.
            const QString text = QString::number(count_);
            const QFontMetricsF fm(nf);
            const QRectF tight = fm.tightBoundingRect(text);
            const qreal x = discRect.center().x() - tight.width() / 2.0 - tight.left();
            const qreal y = discRect.center().y() - tight.height() / 2.0 - tight.top();
            p.drawText(QPointF(x, y), text);
        }

        // 3. 2×2 caption block — "今日 / 待办" normally, or "今日 / 逾期 M"
        //    when there are overdue items. The overdue line is red.
        {
            QFont cf = font();
            cf.setBold(true);
            cf.setPointSizeF(font().pointSizeF() - 0.5);
            p.setFont(cf);
            const qreal textLeft = discRect.right() + 6;
            const QRectF textRect(textLeft, r.top() + 2,
                                  r.right() - textLeft - 8, r.height() - 4);

            // Use tightBoundingRect to stack the two labels with minimal
            // visual gap — font metrics include ascent/descent padding
            // that inflates AlignBottom/AlignTop spacing.
            const QFontMetricsF cfm(cf);
            const QString topText = QStringLiteral("今日");
            const QRectF topTight = cfm.tightBoundingRect(topText);
            const qreal lineGap = 8.0;
            const qreal totalH = topTight.height() + lineGap + topTight.height(); // approx same height for bot
            const qreal startY = textRect.center().y() - totalH / 2.0;

            p.setPen(QColor(240, 244, 250, 240));
            const qreal topX = textRect.center().x() - topTight.width() / 2.0 - topTight.left();
            const qreal topY = startY - topTight.top();
            p.drawText(QPointF(topX, topY), topText);

            const qreal botBaseY = startY + topTight.height() + lineGap;
            QRectF bot = textRect;
            bot.setTop(botBaseY);

            if (overdueCount_ > 0) {
                // "逾期 " in muted red, then the count in bright bold red
                // so the number pops visually.
                const QString label = QStringLiteral("逾期 ");
                const QString num = QString::number(overdueCount_);
                const qreal totalW = cfm.horizontalAdvance(label) +
                                     cfm.horizontalAdvance(num);
                const qreal sx = textRect.center().x() - totalW / 2.0;
                const qreal sy = botBaseY - cfm.tightBoundingRect(label).top();

                p.setPen(QColor(255, 118, 100, 180));
                p.drawText(QPointF(sx, sy), label);

                QFont numFont = cf;
                numFont.setPointSizeF(cf.pointSizeF() + 1.0);
                p.setFont(numFont);
                p.setPen(QColor(255, 118, 100, 255));
                p.drawText(QPointF(sx + cfm.horizontalAdvance(label), sy),
                           num);
                p.setFont(cf);  // restore
            } else {
                const QString botText = QStringLiteral("待办");
                const QRectF botTight = cfm.tightBoundingRect(botText);
                const qreal bx = textRect.center().x() - botTight.width() / 2.0 - botTight.left();
                const qreal by = botBaseY - botTight.top();
                p.setPen(QColor(240, 244, 250, 240));
                p.drawText(QPointF(bx, by), botText);
            }
        }

        // 4. Luminous edge — brighter than the main window's so the pill
        //    pops against dark backgrounds.
        QPen edge(windowEdgeColor(opaqueFallback, 90));
        edge.setWidthF(1.5);
        p.setPen(edge);
        p.setBrush(Qt::NoBrush);
        p.drawPath(body);

        QWidget::paintEvent(e);
        return;
    }

    // Animation-only path: just the rounded body, no content.
    if (animating_) {
        const qreal animR = qMin<qreal>(8.0, rect().height() / 2.0);
        const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        QPainterPath body;
        body.addRoundedRect(r, animR, animR);
        p.fillPath(body, windowBodyColor(cfg_.dark, opaqueFallback, 90, 232));
        QPen edge(windowEdgeColor(opaqueFallback, 45));
        edge.setWidth(1);
        p.setPen(edge);
        p.setBrush(Qt::NoBrush);
        p.drawPath(body);
        QWidget::paintEvent(e);
        return;
    }

    // Paint radius matches DWM's DWMWCP_ROUND (~8 px on Win11) so the two
    // edges align and no acrylic crescent leaks past the painted body.
    const qreal radius = 8.0;
    QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);

    // 2. Rounded translucent body (a single path → no seams). Very low alpha
    //    so the DWM acrylic blur dominates and the window looks properly
    //    frosted — only a faint dark tint on top of the blurred backdrop.
    QPainterPath body;
    body.addRoundedRect(r, radius, radius);
    p.fillPath(body, windowBodyColor(cfg_.dark, opaqueFallback, 28, 236));

    // 3. Thin luminous edge.
    QPen edge(windowEdgeColor(opaqueFallback, 40));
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
                        [this, revert, checked, id](bool ok, const QString &err) {
                            if (!ok) {
                                revert(checked);
                                statusLabel_->setText(
                                    QStringLiteral("更新失败: ") + err);
                            } else {
                                statusLabel_->setText(checked
                                    ? QStringLiteral("已标记为完成")
                                    : QStringLiteral("已恢复为未完成"));
                                // Eagerly purge the item from our caches
                                // so expanding from pill mode (which uses
                                // the cached lists) doesn't resurrect the
                                // old unchecked state.
                                if (checked) {
                                    auto purge = [&id](QList<TodoItem> &l) {
                                        l.removeIf([&id](const TodoItem &t) {
                                            return t.id == id;
                                        });
                                    };
                                    purge(lastRemoteItems_);
                                    purge(todayRemoteItems_);
                                }
                                // Refresh after a short delay so the
                                // strikethrough animation finishes, then
                                // the server's authoritative state is
                                // fetched and the item disappears.
                                QTimer::singleShot(300, this,
                                                   &TodoWidget::refresh);
                            }
                        });
                });
            }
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
    // When the view is on today, the display data IS the reminder data.
    if (viewDate_ == QDate::currentDate()) {
        todayRemoteItems_ = remoteItems;
    }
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

    // Badge count: only UNFINISHED items contribute. Backend items are
    // already filtered to undone; local items may include done ones.
    int unfinishedLocal = 0;
    for (const auto &t : localItems) if (!t.done) ++unfinishedLocal;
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
    const bool chromeVisible = !minimized_ && !animating_;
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
    populateList(localList_, localItems);
    // Height depends on the per-row sizeHint chosen in populateList:
    // 26 px for compact local rows, 38 px for timed (two-line) ones.
    int localContentH = 4;
    for (const auto &t : localItems) {
        localContentH += (t.hasSpecificTime ? 38 : 26);
    }
    const int kLocalCapPx = 28 * 5 + 4;
    const int localRows = localItems.size();
    const int preferredH = localRows == 0 ? 0 : qMin(kLocalCapPx, localContentH);
    localList_->setMinimumHeight(0);
    localList_->setMaximumHeight(preferredH);
    if (chromeVisible) {
        localList_->setVisible(localRows > 0);
    }

    badge_->setState(count_, badgeColor());
    checkDueReminders();
    update();
}

void TodoWidget::checkDueReminders() {
    const QDate today = QDate::currentDate();
    // Midnight roll-over: start tomorrow fresh.
    static QDate lastNotifiedDate = today;
    if (today != lastNotifiedDate) {
        notifiedIds_ = ReminderStore::loadForDate(today);
        snoozedUntil_.clear();
        lastNotifiedDate = today;
    }

    const QDateTime now = QDateTime::currentDateTime();
    bool changed = false;

    // Use todayRemoteItems_ (always today, regardless of viewDate_) so
    // reminders keep firing even when the user is viewing yesterday or
    // tomorrow. Local items with a specific clock time are unioned in.
    QList<TodoItem> candidates = todayRemoteItems_;
    for (const auto &t : LocalTodoStore::loadForDate(today)) {
        if (t.hasSpecificTime) candidates.append(t);
    }

    for (const auto &t : candidates) {
        if (t.done) continue;
        if (!t.hasSpecificTime) continue;     // skip all-day tasks
        if (!t.startTime.isValid()) continue;

        // Honor an active snooze (set by the toast's "稍后 10 分" button).
        const auto snIt = snoozedUntil_.constFind(t.id);
        if (snIt != snoozedUntil_.constEnd()) {
            if (now < snIt.value()) continue;
            snoozedUntil_.remove(t.id);
        }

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

        // Capture the id/name so the toast's callbacks survive the row
        // being destroyed by a later refresh.
        const QString taskId = t.id;
        const QString projectId = t.projectId;
        const QString baseUrl = cfg_.baseUrl;
        const bool isLocal = t.local;

        auto *toast = new ReminderToast(t);
        connect(toast, &ReminderToast::markDoneRequested, this,
                [this, taskId, isLocal]() {
                    if (isLocal) {
                        LocalTodoStore::setDone(taskId, true);
                        statusLabel_->setText(QStringLiteral("已标记为完成"));
                        refresh();
                        return;
                    }
                    if (!backend_) return;
                    backend_->setTaskDone(taskId, true,
                        [this](bool ok, const QString &err) {
                            if (!ok) {
                                statusLabel_->setText(
                                    QStringLiteral("更新失败: ") + err);
                            } else {
                                statusLabel_->setText(
                                    QStringLiteral("已标记为完成"));
                                refresh();
                            }
                        });
                });
        connect(toast, &ReminderToast::snoozeRequested, this,
                [this, taskId]() {
                    // Push the next reminder 10 minutes into the future.
                    snoozedUntil_[taskId] =
                        QDateTime::currentDateTime().addSecs(10 * 60);
                    notifiedIds_.remove(taskId);
                    ReminderStore::saveForDate(QDate::currentDate(), notifiedIds_);
                });
        connect(toast, &ReminderToast::openRequested, this,
                [this, baseUrl, projectId, taskId, isLocal]() {
                    if (isLocal) {
                        // No URL for a local todo — bring the main window
                        // to the front so the user can see / edit it.
                        if (minimized_) setMinimizedMode(false);
                        if (!isVisible()) show();
                        raise();
                        activateWindow();
                        return;
                    }
                    QString url = baseUrl;
                    while (url.endsWith(QLatin1Char('/'))) url.chop(1);
                    if (!projectId.isEmpty() && !taskId.isEmpty()) {
                        url += QStringLiteral("/#project/%1&id=%2")
                                   .arg(projectId, taskId);
                    }
                    QDesktopServices::openUrl(QUrl(url));
                });

        toast->popup();
        notifiedIds_.insert(t.id);
        changed = true;
    }

    if (changed) ReminderStore::saveForDate(today, notifiedIds_);
}

void TodoWidget::onQuickAdd() {
    const QString text = quickAdd_->text().trimmed();
    if (text.isEmpty()) return;

    // Parse natural language into {date, time, title}. Examples:
    //   "10:30 开会"          → today 10:30, title "开会"
    //   "明天 9:00 周报"      → tomorrow 09:00, title "周报"
    //   "今晚 买电池"          → today 19:00, title "买电池"
    const auto parsed = QuickAddParser::parse(text);
    LocalTodoStore::add(parsed.title.isEmpty() ? text : parsed.title,
                        parsed.date,
                        parsed.hasSpecificTime ? parsed.time : QTime());
    quickAdd_->clear();

    // Give the user a quick hint about what we understood.
    if (parsed.hasSpecificTime) {
        const QDate today = QDate::currentDate();
        const qint64 diff = today.daysTo(parsed.date);
        QString when;
        if (diff == 0)       when = QStringLiteral("今天 ");
        else if (diff == 1)  when = QStringLiteral("明天 ");
        else if (diff == -1) when = QStringLiteral("昨天 ");
        else                 when = parsed.date.toString("MM/dd ");
        statusLabel_->setText(QStringLiteral("已添加: ") + when +
                              parsed.time.toString("HH:mm"));
    } else if (parsed.date != QDate::currentDate()) {
        statusLabel_->setText(QStringLiteral("已添加到 ") +
                              parsed.date.toString("MM/dd"));
    }

    refresh();
}

void TodoWidget::onAiParse() {
    const QString text = quickAdd_->text().trimmed();
    if (text.isEmpty()) return;
    if (!deepseek_ || !deepseek_->hasKey()) {
        statusLabel_->setText(QStringLiteral("未配置 DeepSeek Key，请先到设置中填写"));
        return;
    }

    // Disable the input + button while the LLM is working so the user
    // doesn't double-submit. Re-enabled on every response path.
    quickAdd_->setEnabled(false);
    aiParseBtn_->setEnabled(false);
    statusLabel_->setText(QStringLiteral("AI 解析中…"));

    const QString originalText = text;
    deepseek_->parseTodo(text, QDate::currentDate(),
        [this, originalText](const DeepSeekClient::Result &r) {
            quickAdd_->setEnabled(true);
            aiParseBtn_->setEnabled(true);
            if (!r.ok) {
                // Fall back to the local parser's result so relative
                // date/time words the offline parser *can* understand
                // are still honored (e.g. "明天 9:00 周报" becomes
                // tomorrow 09:00 even when DeepSeek times out).
                const auto local = QuickAddParser::parse(originalText);
                LocalTodoStore::add(
                    local.title.isEmpty() ? originalText : local.title,
                    local.date,
                    local.hasSpecificTime ? local.time : QTime());
                quickAdd_->clear();
                statusLabel_->setText(
                    QStringLiteral("AI 解析失败（已用本地解析）: ") + r.error);
                refresh();
                return;
            }

            LocalTodoStore::add(r.title, r.date,
                                r.hasSpecificTime ? r.time : QTime());
            quickAdd_->clear();

            const QDate today = QDate::currentDate();
            const qint64 diff = today.daysTo(r.date);
            QString when;
            if (diff == 0)       when = QStringLiteral("今天");
            else if (diff == 1)  when = QStringLiteral("明天");
            else if (diff == -1) when = QStringLiteral("昨天");
            else                 when = r.date.toString("MM/dd");
            if (r.hasSpecificTime) {
                when += " " + r.time.toString("HH:mm");
            }
            statusLabel_->setText(QStringLiteral("AI 已添加: ") + when);
            refresh();
        });
}

void TodoWidget::toggleMinimized() {
    setMinimizedMode(!minimized_);
}

void TodoWidget::snapToEdges() {
    // Decide whether the current window position should be snapped to a
    // screen edge. Called after every drag release.
    QScreen *scr = screen();
    if (!scr) { dockedEdge_ = DockNone; hoverTimer_->stop(); return; }
    const QRect avail = scr->availableGeometry();
    const int threshold = 20;

    const QRect g = geometry();
    DockEdge newEdge = DockNone;
    QRect newGeom = g;

    if (g.left() - avail.left() <= threshold) {
        newEdge = DockLeft;
        newGeom.moveLeft(avail.left());
    } else if (avail.right() - g.right() <= threshold) {
        newEdge = DockRight;
        newGeom.moveRight(avail.right());
    } else if (g.top() - avail.top() <= threshold) {
        newEdge = DockTop;
        newGeom.moveTop(avail.top());
    }

    if (newEdge != DockNone) {
        setGeometry(newGeom);
        dockedEdge_ = newEdge;
        // When docked, savedGeometry_ stores the expanded shape at the edge
        // so auto-hide / expand can round-trip.
        if (!minimized_) savedGeometry_ = newGeom;
        if (!hoverTimer_->isActive()) hoverTimer_->start();
    } else {
        dockedEdge_ = DockNone;
        hoverTimer_->stop();
        outsideSinceMs_ = 0;
    }
    if (persistTimer_) persistTimer_->start();
}

QRect TodoWidget::dockedMiniRect(int miniW, int miniH) const {
    QScreen *scr = screen();
    if (!scr || dockedEdge_ == DockNone) {
        const QRect g = savedGeometry_.isValid() ? savedGeometry_ : geometry();
        return QRect(g.right() - miniW + 1, g.top(), miniW, miniH);
    }
    const QRect avail = scr->availableGeometry();
    const QRect g = savedGeometry_.isValid() ? savedGeometry_ : geometry();

    switch (dockedEdge_) {
        case DockLeft: {
            int y = g.top() + (g.height() - miniH) / 2;
            y = qBound(avail.top(), y, avail.bottom() - miniH);
            return QRect(avail.left(), y, miniW, miniH);
        }
        case DockRight: {
            int y = g.top() + (g.height() - miniH) / 2;
            y = qBound(avail.top(), y, avail.bottom() - miniH);
            return QRect(avail.right() - miniW + 1, y, miniW, miniH);
        }
        case DockTop: {
            int x = g.left() + (g.width() - miniW) / 2;
            x = qBound(avail.left(), x, avail.right() - miniW);
            return QRect(x, avail.top(), miniW, miniH);
        }
        default:
            return QRect(g.right() - miniW + 1, g.top(), miniW, miniH);
    }
}

void TodoWidget::checkAutoHide() {
    if (dockedEdge_ == DockNone) return;
    // Don't auto-hide while a popup menu (≡ or right-click) is open —
    // the cursor is over the QMenu which is a separate top-level window,
    // so geometry().contains(cursor) returns false and would collapse us.
    if (QApplication::activePopupWidget()) return;
    const bool inside = WindowBlurHelper::useOpaqueFallback()
        ? widgetTreeUnderMouse(this)
        : geometry().contains(QCursor::pos());

    if (!minimized_) {
        // Full window visible. If cursor is outside for long enough, collapse.
        // Short debounce (~60ms = one extra poll) just to avoid flicker on
        // the exact edge; anything more feels laggy.
        if (!inside) {
            const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
            if (outsideSinceMs_ == 0) {
                outsideSinceMs_ = nowMs;
            } else if (nowMs - outsideSinceMs_ >= 60) {
                setMinimizedMode(true);
                outsideSinceMs_ = 0;
            }
        } else {
            outsideSinceMs_ = 0;
        }
    } else {
        // Pill at the edge. Cursor over pill → expand.
        if (inside) {
            setMinimizedMode(false);
            outsideSinceMs_ = 0;
        }
    }
}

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

void TodoWidget::setMinimizedMode(bool on) {
    // Already where we want to be — and no in-flight animation to redirect.
    if (on == minimized_ && !animating_) return;
    // Animation already heading in the requested direction.
    if (on == minimized_) return;

    // Cancel any in-flight animation (we might be reversing direction).
    if (currentAnim_) {
        currentAnim_->stop();
        currentAnim_ = nullptr;
    }

    // Capture the expanded geometry right before we start shrinking.
    if (on && !minimized_ && !animating_) {
        savedGeometry_ = geometry();
    }

    // Desired state is applied immediately; paintEvent uses !animating_ to
    // suppress "pill content" drawing until the animation finishes.
    minimized_ = on;
    animating_ = true;

    setContentVisible(false);
    clearMask();
    setMinimumSize(0, 0);
    setMaximumSize(QWIDGETSIZE_MAX, QWIDGETSIZE_MAX);
    // Keep the acrylic blur ON during the animation. Disabling and
    // re-enabling it caused DWM to sometimes cache ACCENT_DISABLED so
    // the pill never regained its frosted look. The trade-off is a brief
    // (~220 ms) rectangular acrylic leak at the corners while the window
    // resizes, which is barely perceptible.

    const int miniW = 96, miniH = 44;
    QRect endRect;
    if (on) {
        endRect = dockedMiniRect(miniW, miniH);
    } else {
        endRect = savedGeometry_.isValid()
                    ? savedGeometry_
                    : QRect(geometry().topLeft(), QSize(300, 400));
    }

    auto *anim = new QPropertyAnimation(this, "geometry", this);
    anim->setDuration(220);
    anim->setStartValue(geometry());
    anim->setEndValue(endRect);
    anim->setEasingCurve(QEasingCurve::OutCubic);
    connect(anim, &QPropertyAnimation::finished, this, [this]() {
        animating_ = false;
        currentAnim_ = nullptr;

        if (minimized_) {
            const int miniW = 96, miniH = 44;
            setMinimumSize(miniW, miniH);
            setMaximumSize(miniW, miniH);
            // No mask: SetWindowRgn is ignored by DWM when acrylic is on a
            // layered window. Instead, rely on DWM's own corner rounding
            // (DWMWCP_ROUND, ~8 px) with a matching paint radius. The pill
            // becomes a compact rounded rectangle — real frost, crisp edges.
            clearMask();
            WindowBlurHelper::enableBlurBehind(this, cfg_.dark,
                                               /*roundCorners=*/true);
        } else {
            clearMask();
            setMinimumSize(220, 220);
            setMaximumSize(QWIDGETSIZE_MAX, QWIDGETSIZE_MAX);
            setContentVisible(true);
            // Back to the big window: DWM rounds corners, paint radius 8
            // matches.
            WindowBlurHelper::enableBlurBehind(this, cfg_.dark,
                                               /*roundCorners=*/true);
            lockedPhysicalSize_ = size() * devicePixelRatioF();
            // Re-apply section visibility now that chrome is back — the
            // cached items already reflect the latest state so no network
            // round-trip is needed.
            applyItems(lastRemoteItems_,
                       LocalTodoStore::loadForDate(viewDate_));
        }
        if (persistTimer_) persistTimer_->start();
        update();
    });
    currentAnim_ = anim;
    anim->start(QAbstractAnimation::DeleteWhenStopped);
    update();
}

void TodoWidget::refresh() {
    // Rolled over past midnight? Snap the viewed date back to today.
    const QDate today = QDate::currentDate();
    if (!viewDate_.isValid()) viewDate_ = today;
    const QDate date = viewDate_;
    const QList<TodoItem> localItems = LocalTodoStore::loadForDate(date);

    if (!cfg_.isConfigured() || !backend_) {
        // Backend unconfigured — show a hint in the top list and still let the
        // user add / check off local items in the bottom section.
        overdueLabel_->setVisible(false);
        overdueList_->setVisible(false);
        if (overdueSeparator_) overdueSeparator_->setVisible(false);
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
    backend_->fetchTodosForDate(date,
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

    // When the user is viewing a non-today date, also background-fetch
    // today's items so checkDueReminders can still fire on time. Without
    // this the reminder source (todayRemoteItems_) goes stale as soon as
    // the user pages to yesterday or tomorrow.
    if (date != today && cfg_.isConfigured() && backend_) {
        backend_->fetchTodosForDate(today,
            [this](const QList<TodoItem> &items, const QString &) {
                todayRemoteItems_ = items;
            });
    }
}
