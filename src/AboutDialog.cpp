#include "AboutDialog.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QToolButton>
#include <QPainter>
#include "SurfacePainter.h"
#include <QPixmap>
#include <QMouseEvent>
#include <QShowEvent>
#include <QApplication>
#include <QDesktopServices>
#include <QUrl>

#include "WindowBlurHelper.h"

#ifndef MTODO_VERSION
#  define MTODO_VERSION "0.1.0"
#endif

static QString buildAboutQss(bool dark) {
    const QString fg  = dark ? "#E6EDF5" : "#1C2330";
    const QString sub = dark ? "#8FB7E2" : "#2A6CB0";
    const QString desc = dark ? "#C8D2E0" : "#3A4858";
    const QString bg  = dark ? "#1C2330" : "#F0F3F7";
    const QString bdr = dark ? "#2F3945" : "#C8D2DD";
    const QString bdrH = dark ? "#3A4552" : "#90A0B0";
    const QString bgH = dark ? "#242C3B" : "#E0E6EE";
    return QStringLiteral(
        "AboutDialog { background: transparent; }"
        "AboutDialog QLabel { color: %1; background: transparent; }"
        "AboutDialog QLabel#name { font-size: 18pt; font-weight: 700; }"
        "AboutDialog QLabel#version { color: %2; }"
        "AboutDialog QLabel#desc { color: %3; }"
        "AboutDialog QLabel a { color: #7FB3E8; }"
        "AboutDialog QPushButton {"
        "  color: %1; background-color: %4; border: 1px solid %5;"
        "  border-radius: 6px; padding: 6px 18px; min-width: 72px; }"
        "AboutDialog QPushButton:hover {"
        "  background-color: %6; border: 1px solid %7; }"
    ).arg(fg, sub, desc, bg, bdr, bgH, bdrH);
}

AboutDialog::AboutDialog(bool dark, QWidget *parent)
    : QDialog(parent), dark_(dark) {
    setWindowTitle(QStringLiteral("关于 MTodo"));
    setModal(true);
    setWindowFlags(Qt::Dialog | Qt::FramelessWindowHint);
    setAttribute(Qt::WA_TranslucentBackground);
    setFont(QApplication::font());
    setStyleSheet(buildAboutQss(dark));
    resize(380, 260);
    buildUi();
}

static QPixmap makeLogoPixmap(int size) {
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setBrush(QColor(45, 127, 211));
    p.setPen(Qt::NoPen);
    p.drawRoundedRect(QRectF(2, 2, size - 4, size - 4), size / 6.0, size / 6.0);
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

void AboutDialog::buildUi() {
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(14, 10, 14, 14);
    root->setSpacing(8);

    // ---- Title bar with drag + close ----
    titleBar_ = new QWidget();
    titleBar_->setFixedHeight(30);
    titleBar_->setCursor(Qt::SizeAllCursor);
    auto *tb = new QHBoxLayout(titleBar_);
    tb->setContentsMargins(4, 0, 0, 0);
    tb->setSpacing(6);
    auto *titleLabel = new QLabel(QStringLiteral("关于"));
    {
        QFont f = titleLabel->font();
        f.setBold(true);
        f.setPointSizeF(f.pointSizeF() + 0.5);
        titleLabel->setFont(f);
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
        "  color: %1; background-color: transparent;"
        "  border: none; border-radius: 11px;"
        "  font-size: 16px; font-weight: bold;"
        "}"
        "QToolButton:hover { background-color: #C13B3B; color: white; }")
        .arg(dark_ ? "#E6EDF5" : "#1C2330"));
    connect(closeBtn, &QToolButton::clicked, this, &QDialog::accept);
    tb->addWidget(closeBtn);
    root->addWidget(titleBar_);

    // ---- Body: logo + name/version + description ----
    auto *body = new QHBoxLayout();
    body->setContentsMargins(12, 6, 12, 6);
    body->setSpacing(16);

    auto *logo = new QLabel();
    logo->setFixedSize(72, 72);
    logo->setPixmap(makeLogoPixmap(72));
    body->addWidget(logo, 0, Qt::AlignTop);

    auto *col = new QVBoxLayout();
    col->setContentsMargins(0, 0, 0, 0);
    col->setSpacing(4);

    auto *name = new QLabel(QStringLiteral("MTodo"));
    name->setObjectName("name");
    col->addWidget(name);

    auto *version = new QLabel(QStringLiteral("版本 ") + QString::fromUtf8(MTODO_VERSION));
    version->setObjectName("version");
    col->addWidget(version);

    auto *desc = new QLabel(QStringLiteral(
        "一个置顶的桌面今日待办窗口，\n"
        "对接 KodBox 项目任务，支持本地快速待办。"));
    desc->setObjectName("desc");
    desc->setWordWrap(true);
    col->addWidget(desc);
    col->addStretch();

    body->addLayout(col, 1);
    root->addLayout(body);
    root->addStretch();
}

void AboutDialog::showEvent(QShowEvent *e) {
    QDialog::showEvent(e);
    WindowBlurHelper::enableBlurBehind(this, dark_);
}

void AboutDialog::paintEvent(QPaintEvent *e) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    SurfacePainter::paintPanel(p, QRectF(rect()), 12.0, dark_, 45);
    QDialog::paintEvent(e);
}

void AboutDialog::mousePressEvent(QMouseEvent *e) {
    if (e->button() == Qt::LeftButton && titleBar_ &&
        titleBar_->geometry().contains(e->position().toPoint())) {
        dragging_ = true;
        dragOffset_ = e->globalPosition().toPoint() - frameGeometry().topLeft();
    }
    QDialog::mousePressEvent(e);
}

void AboutDialog::mouseMoveEvent(QMouseEvent *e) {
    if (dragging_ && (e->buttons() & Qt::LeftButton)) {
        move(e->globalPosition().toPoint() - dragOffset_);
    }
    QDialog::mouseMoveEvent(e);
}

void AboutDialog::mouseReleaseEvent(QMouseEvent *e) {
    if (e->button() == Qt::LeftButton) dragging_ = false;
    QDialog::mouseReleaseEvent(e);
}
