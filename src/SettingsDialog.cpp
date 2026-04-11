#include "SettingsDialog.h"

#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPainter>
#include <QPalette>
#include <QPushButton>
#include <QScreen>
#include <QSettings>
#include <QShowEvent>
#include <QSpinBox>
#include <QStackedWidget>
#include <QToolButton>
#include <QVBoxLayout>
#include <QGridLayout>

#include "SurfacePainter.h"
#include "WindowBlurHelper.h"

#ifndef MTODO_VERSION
#  define MTODO_VERSION "0.4.0"
#endif

// ---- Icon renderers ----

static QPixmap renderSettingsIcon(int sz, const QColor &c) {
    QPixmap pm(sz, sz);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    const qreal lw = qMax(1.5, sz / 12.0);
    QPen pen(c, lw, Qt::SolidLine, Qt::RoundCap);
    p.setPen(pen);
    const qreal m = sz * 0.18, r = sz - m;
    const qreal y1 = sz * 0.26, y2 = sz * 0.50, y3 = sz * 0.74;
    p.drawLine(QPointF(m, y1), QPointF(r, y1));
    p.drawLine(QPointF(m, y2), QPointF(r, y2));
    p.drawLine(QPointF(m, y3), QPointF(r, y3));
    p.setPen(Qt::NoPen);
    p.setBrush(c);
    const qreal kr = lw * 1.3;
    p.drawEllipse(QPointF(sz * 0.62, y1), kr, kr);
    p.drawEllipse(QPointF(sz * 0.35, y2), kr, kr);
    p.drawEllipse(QPointF(sz * 0.52, y3), kr, kr);
    return pm;
}

static QPixmap renderAccountIcon(int sz, const QColor &c) {
    QPixmap pm(sz, sz);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(c);
    p.drawEllipse(QPointF(sz * 0.5, sz * 0.30), sz * 0.15, sz * 0.15);
    QPainterPath body;
    body.addRoundedRect(QRectF(sz * 0.24, sz * 0.52, sz * 0.52, sz * 0.28),
                        sz * 0.14, sz * 0.14);
    p.drawPath(body);
    return pm;
}

static QPixmap renderInfoIcon(int sz, const QColor &c) {
    QPixmap pm(sz, sz);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    const qreal lw = qMax(1.4, sz / 11.0);
    p.setPen(QPen(c, lw));
    p.setBrush(Qt::NoBrush);
    p.drawEllipse(QPointF(sz * 0.5, sz * 0.5), sz * 0.36, sz * 0.36);
    QFont f;
    f.setPixelSize(qRound(sz * 0.36));
    f.setBold(true);
    f.setItalic(true);
    p.setFont(f);
    p.setPen(c);
    p.drawText(QRectF(0, sz * 0.06, sz, sz), Qt::AlignCenter,
               QStringLiteral("i"));
    return pm;
}

using IconRenderer = QPixmap (*)(int, const QColor &);

static QIcon makeNavIcon(IconRenderer renderer, int logicalSize,
                         const QColor &normal, const QColor &active) {
    QIcon icon;
    for (int scale : {1, 2}) {
        const int s = logicalSize * scale;
        icon.addPixmap(renderer(s, normal), QIcon::Normal, QIcon::Off);
        icon.addPixmap(renderer(s, active), QIcon::Normal, QIcon::On);
    }
    return icon;
}

static QPixmap makeLogoPixmap(int size) {
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setBrush(QColor(45, 127, 211));
    p.setPen(Qt::NoPen);
    p.drawRoundedRect(QRectF(2, 2, size - 4, size - 4),
                      size / 6.0, size / 6.0);
    QPen pen(Qt::white, size / 10.0);
    pen.setCapStyle(Qt::RoundCap);
    pen.setJoinStyle(Qt::RoundJoin);
    p.setPen(pen);
    p.drawLine(QPointF(size * 0.28, size * 0.52),
               QPointF(size * 0.44, size * 0.68));
    p.drawLine(QPointF(size * 0.44, size * 0.68),
               QPointF(size * 0.72, size * 0.34));
    return pm;
}

static QFrame *makeCard(QLayout *layout) {
    auto *card = new QFrame();
    card->setObjectName(QStringLiteral("card"));
    card->setLayout(layout);
    return card;
}

// ---- QSS ----

static QString buildSettingsQss(bool dark) {
    const QString fg   = dark ? "#E6EDF5" : "#1C2330";
    const QString dim  = dark ? "#8A98AB" : "#6A7888";
    const QString bg   = dark ? "#1C2330" : "#FFFFFF";
    const QString bdr  = dark ? "#2F3945" : "#C8D2DD";
    const QString bdrH = dark ? "#3A4552" : "#90A0B0";
    const QString cardBg  = dark ? "rgba(255,255,255,8)"  : "rgba(0,0,0,4)";
    const QString cardBdr = dark ? "rgba(255,255,255,10)" : "rgba(0,0,0,6)";
    const QString sec  = dark ? "#8FB7E2" : "#2A6CB0";
    const QString navH = dark ? "rgba(255,255,255,12)" : "rgba(0,0,0,6)";
    const QString navS = dark ? "rgba(45,127,211,25)"  : "rgba(45,127,211,18)";
    const QString sep  = dark ? "rgba(255,255,255,15)" : "rgba(0,0,0,8)";
    const QString cbH  = dark ? "#222A38" : "#EAF0F6";
    const QString btnBg  = dark ? "#1C2330" : "#F0F3F7";
    const QString btnBgH = dark ? "#242C3B" : "#E0E6EE";

    QString s;
    s += QStringLiteral("SettingsDialog{background:transparent}");
    s += QStringLiteral("SettingsDialog QLabel{color:%1;background:transparent}").arg(fg);
    s += QStringLiteral("SettingsDialog QLabel#section{color:%1;font-weight:bold}").arg(sec);
    s += QStringLiteral("SettingsDialog QLabel#aboutName{font-size:18pt;font-weight:700}");
    s += QStringLiteral("SettingsDialog QLabel#aboutVer{color:%1}").arg(sec);
    s += QStringLiteral("SettingsDialog QLabel#aboutDesc{color:%1}").arg(dim);

    s += QStringLiteral(
        "SettingsDialog QToolButton#navBtn{"
        "background:transparent;border:none;border-radius:8px;"
        "color:%1;font-size:11px;padding:6px 2px}"
        "SettingsDialog QToolButton#navBtn:checked{background-color:%2;color:#2D7FD3}"
        "SettingsDialog QToolButton#navBtn:hover:!checked{background-color:%3}"
    ).arg(dim, navS, navH);

    const QString cardBgFinal = dark ? cardBg : QStringLiteral("rgba(255,255,255,180)");
    s += QStringLiteral(
        "SettingsDialog QFrame#card{background:%1;border:1px solid %2;"
        "border-radius:10px;padding:6px 8px}").arg(cardBgFinal, cardBdr);

    s += QStringLiteral(
        "SettingsDialog QLineEdit,SettingsDialog QComboBox,SettingsDialog QSpinBox{"
        "color:%1;background-color:%2;border:1px solid %3;border-radius:6px;"
        "padding:5px 10px;selection-background-color:#2D7FD3;selection-color:#FFF}"
        "SettingsDialog QLineEdit:hover,SettingsDialog QComboBox:hover,"
        "SettingsDialog QSpinBox:hover{border:1px solid %4}"
        "SettingsDialog QLineEdit:focus,SettingsDialog QComboBox:focus,"
        "SettingsDialog QSpinBox:focus{border:1px solid #2D7FD3}"
    ).arg(fg, bg, bdr, bdrH);

    s += QStringLiteral(
        "SettingsDialog QComboBox::drop-down{border:none;width:18px}"
        "SettingsDialog QComboBox QAbstractItemView{"
        "background-color:%1;color:%2;border:1px solid %3;"
        "selection-background-color:#2D7FD3;selection-color:#FFF;"
        "outline:none;padding:2px}"
    ).arg(bg, fg, bdr);

    s += QStringLiteral(
        "SettingsDialog QCheckBox{color:%1;spacing:8px;background:transparent}"
        "SettingsDialog QCheckBox::indicator{width:16px;height:16px;"
        "border:1px solid %2;border-radius:3px;background-color:%3}"
        "SettingsDialog QCheckBox::indicator:hover{background-color:%4}"
        "SettingsDialog QCheckBox::indicator:checked{"
        "border:1px solid #2D7FD3;background-color:#2D7FD3}"
    ).arg(fg, bdrH, bg, cbH);

    s += QStringLiteral(
        "SettingsDialog QPushButton{color:%1;background-color:%2;"
        "border:1px solid %3;border-radius:6px;padding:6px 18px;min-width:72px}"
        "SettingsDialog QPushButton:hover{background-color:%4;border:1px solid %5}"
        "SettingsDialog QPushButton:default{"
        "background-color:#2D7FD3;border:1px solid #2D7FD3;color:#FFF}"
        "SettingsDialog QPushButton:default:hover{"
        "background-color:#3A8CE0;border:1px solid #3A8CE0}"
    ).arg(fg, btnBg, bdr, btnBgH, bdrH);

    return s;
}

// ---- Constructor / events ----

SettingsDialog::SettingsDialog(const Config &cfg, QWidget *parent,
                               int initialPage)
    : QDialog(parent), cfg_(cfg), initialPage_(initialPage) {
    setWindowTitle(QStringLiteral("MTodo 设置"));
    setModal(true);
    setWindowFlags(Qt::Dialog | Qt::FramelessWindowHint);
    setAttribute(Qt::WA_TranslucentBackground);
    setFont(QApplication::font());
    setStyleSheet(buildSettingsQss(cfg_.dark));
    resize(580, 460);
    buildUi();
    loadFromConfig();
}

void SettingsDialog::showEvent(QShowEvent *e) {
    QDialog::showEvent(e);
    WindowBlurHelper::enableBlurBehind(this, cfg_.dark);
    // Center on the screen containing the parent widget.
    QScreen *scr = parentWidget() ? parentWidget()->screen() : nullptr;
    if (!scr) scr = QGuiApplication::primaryScreen();
    if (scr) {
        const QRect avail = scr->availableGeometry();
        move(avail.center() - QPoint(width() / 2, height() / 2));
    }
}

void SettingsDialog::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    SurfacePainter::paintPanel(p, QRectF(rect()), 12.0, cfg_.dark, 45);
}

// ---- UI assembly ----

void SettingsDialog::buildUi() {
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(14, 10, 14, 14);
    root->setSpacing(0);

    // ---- Title bar ----
    titleBar_ = new QWidget();
    titleBar_->setFixedHeight(32);
    titleBar_->setCursor(Qt::SizeAllCursor);
    auto *tb = new QHBoxLayout(titleBar_);
    tb->setContentsMargins(6, 0, 0, 0);
    tb->setSpacing(6);

    auto *titleLabel = new QLabel(QStringLiteral("MTodo 设置"));
    {
        QFont f = titleLabel->font();
        f.setBold(true);
        f.setPointSizeF(f.pointSizeF() + 0.5);
        titleLabel->setFont(f);
    }
    tb->addWidget(titleLabel);
    tb->addStretch();

    auto *closeBtn = new QToolButton();
    closeBtn->setText(QStringLiteral("\u00D7"));
    closeBtn->setFocusPolicy(Qt::NoFocus);
    closeBtn->setCursor(Qt::PointingHandCursor);
    closeBtn->setFixedSize(22, 22);
    closeBtn->setStyleSheet(QString(
        "QToolButton{color:%1;background:transparent;border:none;"
        "border-radius:11px;font-size:16px;font-weight:bold}"
        "QToolButton:hover{background-color:#C13B3B;color:white}")
        .arg(cfg_.dark ? "#E6EDF5" : "#1C2330"));
    connect(closeBtn, &QToolButton::clicked, this, &QDialog::reject);
    tb->addWidget(closeBtn);
    root->addWidget(titleBar_);
    root->addSpacing(6);

    // ---- Body: sidebar | sep | content ----
    auto *body = new QHBoxLayout();
    body->setContentsMargins(0, 0, 0, 0);
    body->setSpacing(0);

    // Sidebar navigation
    auto *sideWidget = new QWidget();
    sideWidget->setFixedWidth(82);
    auto *sideLayout = new QVBoxLayout(sideWidget);
    sideLayout->setContentsMargins(4, 4, 4, 4);
    sideLayout->setSpacing(2);

    navGroup_ = new QButtonGroup(this);
    navGroup_->setExclusive(true);

    const QColor iconNormal(cfg_.dark ? "#8A98AB" : "#6A7888");
    const QColor iconActive("#2D7FD3");

    auto makeNav = [&](IconRenderer renderer, const QString &text, int id) {
        auto *btn = new QToolButton();
        btn->setObjectName(QStringLiteral("navBtn"));
        btn->setIcon(makeNavIcon(renderer, 22, iconNormal, iconActive));
        btn->setIconSize(QSize(22, 22));
        btn->setText(text);
        btn->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
        btn->setCheckable(true);
        btn->setFixedSize(72, 52);
        btn->setCursor(Qt::PointingHandCursor);
        btn->setFocusPolicy(Qt::NoFocus);
        navGroup_->addButton(btn, id);
        sideLayout->addWidget(btn, 0, Qt::AlignHCenter);
    };

    makeNav(renderSettingsIcon, QStringLiteral("通用"), GeneralPage);
    makeNav(renderAccountIcon, QStringLiteral("账号"), AccountPage);
    sideLayout->addStretch();
    makeNav(renderInfoIcon, QStringLiteral("关于"), AboutPage);

    body->addWidget(sideWidget);

    // Content stack (no separator — card backgrounds provide visual separation)
    contentStack_ = new QStackedWidget();
    contentStack_->addWidget(buildGeneralPage());
    contentStack_->addWidget(buildAccountPage());
    contentStack_->addWidget(buildAboutPage());
    body->addWidget(contentStack_, 1);

    connect(navGroup_, &QButtonGroup::idClicked,
            contentStack_, &QStackedWidget::setCurrentIndex);

    root->addLayout(body, 1);
    root->addSpacing(8);

    // ---- Footer: OK / Cancel ----
    auto *footer = new QHBoxLayout();
    footer->setContentsMargins(0, 0, 4, 0);
    footer->addStretch();
    auto *cancelBtn = new QPushButton(QStringLiteral("取消"));
    cancelBtn->setAutoDefault(false);
    auto *okBtn = new QPushButton(QStringLiteral("确定"));
    okBtn->setDefault(true);
    footer->addWidget(cancelBtn);
    footer->addSpacing(6);
    footer->addWidget(okBtn);
    root->addLayout(footer);

    connect(okBtn, &QPushButton::clicked, this, &SettingsDialog::onAccept);
    connect(cancelBtn, &QPushButton::clicked, this, &QDialog::reject);

    // Apply initial page
    if (auto *btn = navGroup_->button(initialPage_))
        btn->setChecked(true);
    contentStack_->setCurrentIndex(initialPage_);
}

// ---- Page builders ----

QWidget *SettingsDialog::buildGeneralPage() {
    auto *page = new QWidget();
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(16, 10, 16, 10);
    layout->setSpacing(12);

    auto makeGrid = []() {
        auto *g = new QGridLayout();
        g->setContentsMargins(14, 10, 14, 10);
        g->setHorizontalSpacing(12);
        g->setVerticalSpacing(12);
        g->setColumnStretch(0, 1);
        g->setColumnStretch(1, 0);
        return g;
    };

    // Section: 外观与行为
    auto *sec1 = new QLabel(QStringLiteral("外观与行为"));
    sec1->setObjectName(QStringLiteral("section"));
    layout->addWidget(sec1);
    {
        auto *g = makeGrid();

        themeCombo_ = new QComboBox();
        themeCombo_->addItem(QStringLiteral("深色"), "dark");
        themeCombo_->addItem(QStringLiteral("浅色"), "light");
        themeCombo_->addItem(QStringLiteral("跟随系统"), "system");
        g->addWidget(new QLabel(QStringLiteral("主题")), 0, 0, Qt::AlignLeft | Qt::AlignVCenter);
        g->addWidget(themeCombo_, 0, 1, Qt::AlignRight | Qt::AlignVCenter);

        refreshSpin_ = new QSpinBox();
        refreshSpin_->setRange(15, 3600);
        refreshSpin_->setSuffix(QStringLiteral(" 秒"));
        g->addWidget(new QLabel(QStringLiteral("刷新间隔")), 1, 0, Qt::AlignLeft | Qt::AlignVCenter);
        g->addWidget(refreshSpin_, 1, 1, Qt::AlignRight | Qt::AlignVCenter);

        retainSpin_ = new QSpinBox();
        retainSpin_->setRange(1, 30);
        retainSpin_->setSuffix(QStringLiteral(" 天"));
        g->addWidget(new QLabel(QStringLiteral("本地已完成保留")), 2, 0, Qt::AlignLeft | Qt::AlignVCenter);
        g->addWidget(retainSpin_, 2, 1, Qt::AlignRight | Qt::AlignVCenter);

        autoStartCheck_ = new QCheckBox(QStringLiteral("开机自启动"));
        g->addWidget(autoStartCheck_, 3, 0, 1, 2, Qt::AlignLeft | Qt::AlignVCenter);

        layout->addWidget(makeCard(g));
    }

    // Section: 高级
    auto *sec2 = new QLabel(QStringLiteral("高级"));
    sec2->setObjectName(QStringLiteral("section"));
    layout->addWidget(sec2);
    {
        auto *g = makeGrid();

        deepseekKeyEdit_ = new QLineEdit();
        deepseekKeyEdit_->setEchoMode(QLineEdit::Password);
        deepseekKeyEdit_->setPlaceholderText(
            QStringLiteral("sk-... (留空禁用 AI)"));
        g->addWidget(new QLabel(QStringLiteral("DeepSeek Key")), 0, 0, Qt::AlignLeft | Qt::AlignVCenter);
        g->addWidget(deepseekKeyEdit_, 0, 1);

        auto *pathRow = new QWidget();
        auto *pathLayout = new QHBoxLayout(pathRow);
        pathLayout->setContentsMargins(0, 0, 0, 0);
        pathLayout->setSpacing(6);
        localPathEdit_ = new QLineEdit();
        localPathEdit_->setPlaceholderText(
            QStringLiteral("默认 ~/.mtodo/local.json"));
        auto *browseBtn = new QPushButton(QStringLiteral("浏览…"));
        browseBtn->setAutoDefault(false);
        connect(browseBtn, &QPushButton::clicked, this, [this]() {
            const QString cur = localPathEdit_->text().trimmed();
            const QString dir = cur.isEmpty()
                ? QDir::homePath()
                : QFileInfo(cur).absolutePath();
            const QString picked = QFileDialog::getSaveFileName(
                this, QStringLiteral("选择本地待办文件"),
                dir.isEmpty() ? QDir::homePath() : (dir + "/local.json"),
                QStringLiteral("JSON (*.json);;All files (*)"),
                nullptr, QFileDialog::DontConfirmOverwrite);
            if (!picked.isEmpty())
                localPathEdit_->setText(QDir::toNativeSeparators(picked));
        });
        pathLayout->addWidget(localPathEdit_, 1);
        pathLayout->addWidget(browseBtn, 0);
        g->addWidget(new QLabel(QStringLiteral("本地待办文件")), 1, 0, Qt::AlignLeft | Qt::AlignVCenter);
        g->addWidget(pathRow, 1, 1);

        layout->addWidget(makeCard(g));
    }

    layout->addStretch();
    return page;
}

QWidget *SettingsDialog::buildAccountPage() {
    auto *page = new QWidget();
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(16, 10, 16, 10);
    layout->setSpacing(12);

    // Backend selector
    auto *sec0 = new QLabel(QStringLiteral("后台"));
    sec0->setObjectName(QStringLiteral("section"));
    layout->addWidget(sec0);
    {
        auto *g = new QGridLayout();
        g->setContentsMargins(14, 10, 14, 10);
        g->setHorizontalSpacing(12);
        g->setVerticalSpacing(12);
        g->setColumnStretch(0, 1);
        g->setColumnStretch(1, 0);

        backendCombo_ = new QComboBox();
        backendCombo_->addItem(QStringLiteral("KodBox"), "kodbox");
        g->addWidget(new QLabel(QStringLiteral("后台类型")), 0, 0, Qt::AlignLeft | Qt::AlignVCenter);
        g->addWidget(backendCombo_, 0, 1, Qt::AlignRight | Qt::AlignVCenter);
        layout->addWidget(makeCard(g));
    }

    // KodBox card
    auto *sec = new QLabel(QStringLiteral("KodBox"));
    sec->setObjectName(QStringLiteral("section"));
    layout->addWidget(sec);

    backendPages_ = new QStackedWidget();
    {
        auto *g = new QGridLayout();
        g->setContentsMargins(14, 10, 14, 10);
        g->setHorizontalSpacing(12);
        g->setVerticalSpacing(12);
        g->setColumnStretch(0, 0);
        g->setColumnStretch(1, 1);

        kbBaseUrl_ = new QLineEdit();
        kbBaseUrl_->setPlaceholderText(QStringLiteral("http://your-kodbox-host"));
        kbUser_ = new QLineEdit();
        kbPass_ = new QLineEdit();
        kbPass_->setEchoMode(QLineEdit::Password);

        g->addWidget(new QLabel(QStringLiteral("服务器地址")), 0, 0, Qt::AlignLeft | Qt::AlignVCenter);
        g->addWidget(kbBaseUrl_, 0, 1);
        g->addWidget(new QLabel(QStringLiteral("用户名")), 1, 0, Qt::AlignLeft | Qt::AlignVCenter);
        g->addWidget(kbUser_, 1, 1);
        g->addWidget(new QLabel(QStringLiteral("密码")), 2, 0, Qt::AlignLeft | Qt::AlignVCenter);
        g->addWidget(kbPass_, 2, 1);

        backendPages_->addWidget(makeCard(g));
    }
    layout->addWidget(backendPages_);

    connect(backendCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            backendPages_, &QStackedWidget::setCurrentIndex);

    layout->addStretch();
    return page;
}

QWidget *SettingsDialog::buildAboutPage() {
    auto *page = new QWidget();
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(20, 20, 20, 20);
    layout->setSpacing(0);

    layout->addStretch(1);

    auto *logo = new QLabel();
    logo->setFixedSize(72, 72);
    logo->setPixmap(makeLogoPixmap(72));
    logo->setAlignment(Qt::AlignCenter);
    layout->addWidget(logo, 0, Qt::AlignCenter);

    layout->addSpacing(16);

    auto *name = new QLabel(QStringLiteral("MTodo"));
    name->setObjectName(QStringLiteral("aboutName"));
    name->setAlignment(Qt::AlignCenter);
    layout->addWidget(name);

    layout->addSpacing(4);

    auto *ver = new QLabel(QStringLiteral("版本 ")
                           + QString::fromUtf8(MTODO_VERSION));
    ver->setObjectName(QStringLiteral("aboutVer"));
    ver->setAlignment(Qt::AlignCenter);
    layout->addWidget(ver);

    layout->addSpacing(20);

    auto *desc = new QLabel(QStringLiteral(
        "一个置顶的桌面今日待办窗口，\n"
        "对接 KodBox 项目任务，支持本地快速待办。"));
    desc->setObjectName(QStringLiteral("aboutDesc"));
    desc->setWordWrap(true);
    desc->setAlignment(Qt::AlignCenter);
    layout->addWidget(desc);

    layout->addStretch(1);
    return page;
}

// ---- Config I/O ----

void SettingsDialog::loadFromConfig() {
    // Account
    int idx = backendCombo_->findData(cfg_.backend);
    if (idx < 0) idx = 0;
    backendCombo_->setCurrentIndex(idx);
    backendPages_->setCurrentIndex(idx);
    kbBaseUrl_->setText(cfg_.baseUrl);
    kbUser_->setText(cfg_.username);
    kbPass_->setText(cfg_.password);
    // General
    {
        int i = themeCombo_->findData(cfg_.themeMode);
        if (i < 0) i = 0;
        themeCombo_->setCurrentIndex(i);
    }
    refreshSpin_->setValue(cfg_.refreshSeconds);
    retainSpin_->setValue(cfg_.retainDays);
    autoStartCheck_->setChecked(cfg_.autoStart);
    localPathEdit_->setText(cfg_.localTodoPath);
    deepseekKeyEdit_->setText(cfg_.deepseekApiKey);
}

void SettingsDialog::onAccept() {
    cfg_.backend = backendCombo_->currentData().toString();
    if (cfg_.backend == "kodbox") {
        cfg_.baseUrl = kbBaseUrl_->text().trimmed();
        cfg_.username = kbUser_->text();
        cfg_.password = kbPass_->text();
    }
    cfg_.refreshSeconds = refreshSpin_->value();
    cfg_.themeMode = themeCombo_->currentData().toString();
    if (cfg_.themeMode == "system") {
#ifdef Q_OS_WIN
        QSettings reg("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\"
                       "CurrentVersion\\Themes\\Personalize",
                       QSettings::NativeFormat);
        cfg_.dark = (reg.value("AppsUseLightTheme", 0).toInt() == 0);
#else
        const auto bg = QGuiApplication::palette().color(QPalette::Window);
        cfg_.dark = (bg.lightnessF() < 0.5);
#endif
    } else {
        cfg_.dark = (cfg_.themeMode != "light");
    }
    cfg_.retainDays = retainSpin_->value();
    cfg_.autoStart = autoStartCheck_->isChecked();
    cfg_.localTodoPath = localPathEdit_->text().trimmed();
    cfg_.deepseekApiKey = deepseekKeyEdit_->text().trimmed();
    accept();
}

// ---- Mouse drag ----

void SettingsDialog::mousePressEvent(QMouseEvent *e) {
    if (e->button() == Qt::LeftButton && titleBar_ &&
        titleBar_->geometry().contains(e->position().toPoint())) {
        dragging_ = true;
        dragOffset_ = e->globalPosition().toPoint() - frameGeometry().topLeft();
    }
    QDialog::mousePressEvent(e);
}

void SettingsDialog::mouseMoveEvent(QMouseEvent *e) {
    if (dragging_ && (e->buttons() & Qt::LeftButton))
        move(e->globalPosition().toPoint() - dragOffset_);
    QDialog::mouseMoveEvent(e);
}

void SettingsDialog::mouseReleaseEvent(QMouseEvent *e) {
    if (e->button() == Qt::LeftButton) dragging_ = false;
    QDialog::mouseReleaseEvent(e);
}
