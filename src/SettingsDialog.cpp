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
#include <QPainterPath>
#include <QShowEvent>
#include <QMouseEvent>
#include <QToolButton>
#include <QPushButton>
#include <QFileDialog>
#include <QFileInfo>
#include <QDir>
#include <QApplication>
#include "WindowBlurHelper.h"

// Colors borrowed from MPaste's settings QSS (solid hex, not rgba-with-alpha).
// Solid borders avoid the aliasing seams that appear at rounded-rect corners
// when a low-alpha border is drawn onto a translucent backdrop.
static const char *kSettingsQss = R"(
SettingsDialog { background: transparent; }
SettingsDialog QLabel {
    color: #E6EDF5;
    background: transparent;
}
SettingsDialog QGroupBox {
    color: #E6EDF5;
    background-color: #1C2330;
    border: 1px solid #2F3945;
    border-radius: 8px;
    margin-top: 14px;
    padding-top: 10px;
}
SettingsDialog QGroupBox::title {
    subcontrol-origin: margin;
    left: 12px;
    padding: 0 6px;
    color: #8FB7E2;
}
SettingsDialog QLineEdit,
SettingsDialog QComboBox,
SettingsDialog QSpinBox {
    color: #E6EDF5;
    background-color: #1C2330;
    border: 1px solid #2F3945;
    border-radius: 6px;
    padding: 5px 10px;
    selection-background-color: #2D7FD3;
    selection-color: #FFFFFF;
}
SettingsDialog QLineEdit:hover,
SettingsDialog QComboBox:hover,
SettingsDialog QSpinBox:hover {
    border: 1px solid #3A4552;
}
SettingsDialog QLineEdit:focus,
SettingsDialog QComboBox:focus,
SettingsDialog QSpinBox:focus {
    border: 1px solid #2D7FD3;
}
SettingsDialog QComboBox::drop-down {
    border: none;
    width: 18px;
}
SettingsDialog QComboBox QAbstractItemView {
    background-color: #1C2330;
    color: #E6EDF5;
    border: 1px solid #2F3945;
    selection-background-color: #2D7FD3;
    selection-color: #FFFFFF;
    outline: none;
    padding: 2px;
}
SettingsDialog QCheckBox {
    color: #E6EDF5;
    spacing: 8px;
    background: transparent;
}
SettingsDialog QCheckBox::indicator {
    width: 16px; height: 16px;
    border: 1px solid #3A4552;
    border-radius: 3px;
    background-color: #1C2330;
}
SettingsDialog QCheckBox::indicator:hover {
    border: 1px solid #4A5665;
    background-color: #222A38;
}
SettingsDialog QCheckBox::indicator:checked {
    border: 1px solid #2D7FD3;
    background-color: #2D7FD3;
}
SettingsDialog QPushButton {
    color: #E6EDF5;
    background-color: #1C2330;
    border: 1px solid #2F3945;
    border-radius: 6px;
    padding: 6px 18px;
    min-width: 72px;
}
SettingsDialog QPushButton:hover {
    background-color: #242C3B;
    border: 1px solid #3A4552;
}
SettingsDialog QPushButton:default {
    background-color: #2D7FD3;
    border: 1px solid #2D7FD3;
    color: #FFFFFF;
}
SettingsDialog QPushButton:default:hover {
    background-color: #3A8CE0;
    border: 1px solid #3A8CE0;
}
)";

SettingsDialog::SettingsDialog(const Config &cfg, QWidget *parent)
    : QDialog(parent), cfg_(cfg) {
    setWindowTitle(QStringLiteral("设置 - MTodo"));
    setModal(true);
    setWindowFlags(Qt::Dialog | Qt::FramelessWindowHint);
    setAttribute(Qt::WA_TranslucentBackground);
    setFont(QApplication::font());
    setStyleSheet(QString::fromUtf8(kSettingsQss));
    resize(440, 400);
    buildUi();
    loadFromConfig();
}

void SettingsDialog::showEvent(QShowEvent *e) {
    QDialog::showEvent(e);
    WindowBlurHelper::enableBlurBehind(this, true);
}

void SettingsDialog::paintEvent(QPaintEvent *e) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const bool opaqueFallback = WindowBlurHelper::useOpaqueFallback();

    // Clear to true transparent so the 4 corners outside the rounded shape
    // don't show any leftover layer and DWM corner rounding can clip cleanly.
    p.setCompositionMode(QPainter::CompositionMode_Clear);
    p.fillRect(rect(), Qt::transparent);
    p.setCompositionMode(QPainter::CompositionMode_SourceOver);

    const qreal radius = 12.0;
    QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    QPainterPath body;
    body.addRoundedRect(r, radius, radius);
    p.fillPath(body, opaqueFallback ? QColor(24, 31, 43, 236)
                                    : QColor(18, 24, 36, 45));
    p.setPen(opaqueFallback ? QColor(255, 255, 255, 72)
                            : QColor(255, 255, 255, 45));
    p.setBrush(Qt::NoBrush);
    p.drawPath(body);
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
        titleLabel->setStyleSheet("color: #E6EDF5; background: transparent;");
    }
    tb->addWidget(titleLabel);
    tb->addStretch();

    auto *closeBtn = new QToolButton();
    closeBtn->setText(QStringLiteral("×"));
    closeBtn->setFocusPolicy(Qt::NoFocus);
    closeBtn->setCursor(Qt::PointingHandCursor);
    closeBtn->setFixedSize(22, 22);
    closeBtn->setStyleSheet(
        "QToolButton {"
        "  color: #E6EDF5;"
        "  background-color: transparent;"
        "  border: none;"
        "  border-radius: 11px;"
        "  font-size: 16px;"
        "  font-weight: bold;"
        "}"
        "QToolButton:hover {"
        "  background-color: #C13B3B;"
        "  color: white;"
        "}");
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
    darkCheck_ = new QCheckBox(QStringLiteral("深色主题"));
    cf->addRow(QString(), darkCheck_);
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
    darkCheck_->setChecked(cfg_.dark);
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
    cfg_.dark = darkCheck_->isChecked();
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
