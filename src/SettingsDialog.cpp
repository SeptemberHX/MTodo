#include "SettingsDialog.h"

#include <QVBoxLayout>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QComboBox>
#include <QLineEdit>
#include <QSpinBox>
#include <QStackedWidget>
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QLabel>
#include <QGroupBox>
#include <QPainter>
#include <QShowEvent>
#include "SurfacePainter.h"
#include <QMouseEvent>
#include <QToolButton>
#include <QPushButton>
#include <QFileDialog>
#include <QSettings>
#include <QFileInfo>
#include <QDir>
#include <QApplication>
#include <QGuiApplication>
#include <QPalette>
#include "WindowBlurHelper.h"

// Colors borrowed from MPaste's settings QSS (solid hex, not rgba-with-alpha).
// Solid borders avoid the aliasing seams that appear at rounded-rect corners
// when a low-alpha border is drawn onto a translucent backdrop.
static QString buildSettingsQss(bool dark) {
    const QString fg      = dark ? "#E6EDF5" : "#1C2330";
    const QString bg      = dark ? "#1C2330" : "#F0F3F7";
    const QString border  = dark ? "#2F3945" : "#C8D2DD";
    const QString borderH = dark ? "#3A4552" : "#90A0B0";
    const QString titleFg = dark ? "#8FB7E2" : "#2A6CB0";
    const QString cbBg    = dark ? "#1C2330" : "#FFFFFF";
    const QString cbBgH   = dark ? "#222A38" : "#EAF0F6";
    const QString btnBg   = dark ? "#1C2330" : "#F0F3F7";
    const QString btnBgH  = dark ? "#242C3B" : "#E0E6EE";
    const QString defBtnBg  = "#2D7FD3";
    const QString defBtnBgH = "#3A8CE0";

    return QStringLiteral(R"(
SettingsDialog { background: transparent; }
SettingsDialog QLabel { color: %1; background: transparent; }
SettingsDialog QGroupBox {
    color: %1; background-color: %2; border: 1px solid %3;
    border-radius: 8px; margin-top: 14px; padding-top: 10px;
}
SettingsDialog QGroupBox::title {
    subcontrol-origin: margin; left: 12px; padding: 0 6px; color: %4;
}
SettingsDialog QLineEdit, SettingsDialog QComboBox, SettingsDialog QSpinBox {
    color: %1; background-color: %2; border: 1px solid %3;
    border-radius: 6px; padding: 5px 10px;
    selection-background-color: #2D7FD3; selection-color: #FFFFFF;
}
SettingsDialog QLineEdit:hover, SettingsDialog QComboBox:hover,
SettingsDialog QSpinBox:hover { border: 1px solid %5; }
SettingsDialog QLineEdit:focus, SettingsDialog QComboBox:focus,
SettingsDialog QSpinBox:focus { border: 1px solid #2D7FD3; }
SettingsDialog QComboBox::drop-down { border: none; width: 18px; }
SettingsDialog QComboBox QAbstractItemView {
    background-color: %2; color: %1; border: 1px solid %3;
    selection-background-color: #2D7FD3; selection-color: #FFFFFF;
    outline: none; padding: 2px;
}
SettingsDialog QCheckBox { color: %1; spacing: 8px; background: transparent; }
SettingsDialog QCheckBox::indicator {
    width: 16px; height: 16px; border: 1px solid %5;
    border-radius: 3px; background-color: %6;
}
SettingsDialog QCheckBox::indicator:hover {
    border: 1px solid %5; background-color: %7;
}
SettingsDialog QCheckBox::indicator:checked {
    border: 1px solid #2D7FD3; background-color: #2D7FD3;
}
SettingsDialog QPushButton {
    color: %1; background-color: %8; border: 1px solid %3;
    border-radius: 6px; padding: 6px 18px; min-width: 72px;
}
SettingsDialog QPushButton:hover {
    background-color: %9; border: 1px solid %5;
}
SettingsDialog QPushButton:default {
    background-color: %10; border: 1px solid %10; color: #FFFFFF;
}
SettingsDialog QPushButton:default:hover {
    background-color: %11; border: 1px solid %11;
}
)").arg(fg, bg, border, titleFg, borderH, cbBg, cbBgH, btnBg, btnBgH)
   .arg(defBtnBg, defBtnBgH);
}

SettingsDialog::SettingsDialog(const Config &cfg, QWidget *parent)
    : QDialog(parent), cfg_(cfg) {
    setWindowTitle(QStringLiteral("设置 - MTodo"));
    setModal(true);
    setWindowFlags(Qt::Dialog | Qt::FramelessWindowHint);
    setAttribute(Qt::WA_TranslucentBackground);
    setFont(QApplication::font());
    setStyleSheet(buildSettingsQss(cfg_.dark));
    resize(440, 400);
    buildUi();
    loadFromConfig();
}

void SettingsDialog::showEvent(QShowEvent *e) {
    QDialog::showEvent(e);
    WindowBlurHelper::enableBlurBehind(this, cfg_.dark);
}

void SettingsDialog::paintEvent(QPaintEvent *e) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    SurfacePainter::paintPanel(p, QRectF(rect()), 12.0, cfg_.dark, 45);
    QDialog::paintEvent(e);
}

void SettingsDialog::buildUi() {
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(14, 10, 14, 14);
    root->setSpacing(10);

    // ---- Title bar with drag area + close button ----
    titleBar_ = new QWidget();
    titleBar_->setObjectName(QStringLiteral("titleBar"));
    titleBar_->setFixedHeight(30);
    titleBar_->setCursor(Qt::SizeAllCursor);
    auto *tb = new QHBoxLayout(titleBar_);
    tb->setContentsMargins(4, 0, 0, 0);
    tb->setSpacing(6);

    auto *titleLabel = new QLabel(QStringLiteral("设置"));
    {
        QFont f = titleLabel->font();
        f.setBold(true);
        f.setPointSizeF(f.pointSizeF() + 0.5);
        titleLabel->setFont(f);
        titleLabel->setStyleSheet(QString("color: %1; background: transparent;")
            .arg(cfg_.dark ? "#E6EDF5" : "#1C2330"));
    }
    tb->addWidget(titleLabel);
    tb->addStretch();

    auto *closeBtn = new QToolButton();
    closeBtn->setText(QStringLiteral("×"));
    closeBtn->setFocusPolicy(Qt::NoFocus);
    closeBtn->setCursor(Qt::PointingHandCursor);
    closeBtn->setFixedSize(22, 22);
    closeBtn->setStyleSheet(QString(
        "QToolButton {"
        "  color: %1;"
        "  background-color: transparent;"
        "  border: none;"
        "  border-radius: 11px;"
        "  font-size: 16px;"
        "  font-weight: bold;"
        "}"
        "QToolButton:hover {"
        "  background-color: #C13B3B;"
        "  color: white;"
        "}").arg(cfg_.dark ? "#E6EDF5" : "#1C2330"));
    connect(closeBtn, &QToolButton::clicked, this, &QDialog::reject);
    tb->addWidget(closeBtn);
    root->addWidget(titleBar_);

    auto *topRow = new QHBoxLayout();
    topRow->addWidget(new QLabel(QStringLiteral("后台类型:")));
    backendCombo_ = new QComboBox();
    backendCombo_->addItem(QStringLiteral("KodBox"), "kodbox");
    // Future backends: backendCombo_->addItem("CalDAV", "caldav"); etc.
    topRow->addWidget(backendCombo_, 1);
    root->addLayout(topRow);

    pages_ = new QStackedWidget();

    // --- KodBox page ---
    auto *kb = new QWidget();
    auto *kbForm = new QFormLayout(kb);
    kbBaseUrl_ = new QLineEdit();
    kbBaseUrl_->setPlaceholderText("http://your-kodbox-host");
    kbUser_ = new QLineEdit();
    kbPass_ = new QLineEdit();
    kbPass_->setEchoMode(QLineEdit::Password);
    kbForm->addRow(QStringLiteral("服务器地址:"), kbBaseUrl_);
    kbForm->addRow(QStringLiteral("用户名:"), kbUser_);
    kbForm->addRow(QStringLiteral("密码:"), kbPass_);
    pages_->addWidget(kb);

    root->addWidget(pages_, 1);

    auto *common = new QGroupBox(QStringLiteral("通用"));
    auto *cf = new QFormLayout(common);
    refreshSpin_ = new QSpinBox();
    refreshSpin_->setRange(15, 3600);
    refreshSpin_->setSuffix(QStringLiteral(" 秒"));
    cf->addRow(QStringLiteral("刷新间隔:"), refreshSpin_);
    themeCombo_ = new QComboBox();
    themeCombo_->addItem(QStringLiteral("深色"), "dark");
    themeCombo_->addItem(QStringLiteral("浅色"), "light");
    themeCombo_->addItem(QStringLiteral("跟随系统"), "system");
    cf->addRow(QStringLiteral("主题:"), themeCombo_);
    autoStartCheck_ = new QCheckBox(QStringLiteral("开机自启动"));
    cf->addRow(QString(), autoStartCheck_);

    // DeepSeek API key — enables the "AI" quick-add parse button.
    deepseekKeyEdit_ = new QLineEdit();
    deepseekKeyEdit_->setEchoMode(QLineEdit::Password);
    deepseekKeyEdit_->setPlaceholderText(QStringLiteral("sk-... (留空禁用 AI)"));
    cf->addRow(QStringLiteral("DeepSeek Key:"), deepseekKeyEdit_);

    // Local-todo file path: lets the user point it at a file inside a
    // synced folder (OneDrive / Dropbox / Syncthing / etc.) to share the
    // quick-todo list across machines without any network code here.
    {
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
            const QString current = localPathEdit_->text().trimmed();
            const QString startDir = current.isEmpty()
                ? QDir::homePath()
                : QFileInfo(current).absolutePath();
            const QString picked = QFileDialog::getSaveFileName(
                this, QStringLiteral("选择本地待办文件"),
                startDir.isEmpty() ? QDir::homePath()
                                   : (startDir + "/local.json"),
                QStringLiteral("JSON (*.json);;All files (*)"),
                nullptr,
                QFileDialog::DontConfirmOverwrite);
            if (!picked.isEmpty()) {
                localPathEdit_->setText(QDir::toNativeSeparators(picked));
            }
        });
        pathLayout->addWidget(localPathEdit_, 1);
        pathLayout->addWidget(browseBtn, 0);
        cf->addRow(QStringLiteral("本地待办文件:"), pathRow);
    }

    root->addWidget(common);

    auto *bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    root->addWidget(bb);
    connect(bb, &QDialogButtonBox::accepted, this, &SettingsDialog::onAccept);
    connect(bb, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(backendCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &SettingsDialog::onBackendChanged);
}

void SettingsDialog::loadFromConfig() {
    int idx = backendCombo_->findData(cfg_.backend);
    if (idx < 0) idx = 0;
    backendCombo_->setCurrentIndex(idx);
    pages_->setCurrentIndex(idx);

    kbBaseUrl_->setText(cfg_.baseUrl);
    kbUser_->setText(cfg_.username);
    kbPass_->setText(cfg_.password);

    refreshSpin_->setValue(cfg_.refreshSeconds);
    {
        int idx = themeCombo_->findData(cfg_.themeMode);
        if (idx < 0) idx = 0;
        themeCombo_->setCurrentIndex(idx);
    }
    autoStartCheck_->setChecked(cfg_.autoStart);
    localPathEdit_->setText(cfg_.localTodoPath);
    deepseekKeyEdit_->setText(cfg_.deepseekApiKey);
}

void SettingsDialog::onBackendChanged(int index) {
    pages_->setCurrentIndex(index);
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
    // Resolve immediately so the caller sees the new dark flag.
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
    cfg_.autoStart = autoStartCheck_->isChecked();
    cfg_.localTodoPath = localPathEdit_->text().trimmed();
    cfg_.deepseekApiKey = deepseekKeyEdit_->text().trimmed();
    accept();
}

void SettingsDialog::mousePressEvent(QMouseEvent *e) {
    if (e->button() == Qt::LeftButton && titleBar_ &&
        titleBar_->geometry().contains(e->position().toPoint())) {
        dragging_ = true;
        dragOffset_ = e->globalPosition().toPoint() - frameGeometry().topLeft();
    }
    QDialog::mousePressEvent(e);
}

void SettingsDialog::mouseMoveEvent(QMouseEvent *e) {
    if (dragging_ && (e->buttons() & Qt::LeftButton)) {
        move(e->globalPosition().toPoint() - dragOffset_);
    }
    QDialog::mouseMoveEvent(e);
}

void SettingsDialog::mouseReleaseEvent(QMouseEvent *e) {
    if (e->button() == Qt::LeftButton) {
        dragging_ = false;
    }
    QDialog::mouseReleaseEvent(e);
}
