#include <QApplication>
#include <QFont>
#include <QFontDatabase>
#include <QMessageBox>
#include <QScreen>

#include "src/Config.h"
#include "src/KodBoxBackend.h"
#include "src/LocalTodoStore.h"
#include "src/TodoWidget.h"
#include "src/AppIcon.h"

static ITodoBackend *createBackend(const Config &cfg) {
    if (!cfg.isConfigured()) return nullptr;
    if (cfg.backend == "kodbox") {
        return new KodBoxBackend(cfg.baseUrl, cfg.username, cfg.password);
    }
    return nullptr;
}

static const char *kGlobalDarkQss = R"(
/* ---- QScrollBar dark glass ---- */
QScrollBar:vertical {
    background: transparent;
    width: 10px;
    margin: 4px 2px 4px 0;
}
QScrollBar::handle:vertical {
    background: rgba(255, 255, 255, 55);
    min-height: 24px;
    border-radius: 4px;
}
QScrollBar::handle:vertical:hover {
    background: rgba(255, 255, 255, 95);
}
QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical {
    height: 0; background: transparent;
}
QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical {
    background: transparent;
}
QScrollBar:horizontal {
    background: transparent;
    height: 10px;
    margin: 0 4px 2px 4px;
}
QScrollBar::handle:horizontal {
    background: rgba(255, 255, 255, 55);
    min-width: 24px;
    border-radius: 4px;
}
QScrollBar::handle:horizontal:hover {
    background: rgba(255, 255, 255, 95);
}
QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal {
    width: 0; background: transparent;
}

QToolTip {
    color: rgba(240, 244, 250, 235);
    background-color: rgba(32, 38, 50, 240);
    border: 1px solid rgba(255, 255, 255, 35);
    padding: 4px 8px;
}
)";

int main(int argc, char *argv[]) {
    QApplication app(argc, argv);
    QApplication::setQuitOnLastWindowClosed(false);
    QApplication::setWindowIcon(makeAppIconMulti());

    // Unified UI font: Microsoft YaHei (微软雅黑) with sensible fallbacks.
    // YaHei renders visually larger than Segoe UI at the same point size,
    // so pin a tighter default to keep the UI compact.
    {
        QFont uiFont(QStringLiteral("Microsoft YaHei"));
        uiFont.setStyleStrategy(QFont::PreferAntialias);
        uiFont.setHintingPreference(QFont::PreferNoHinting);
        uiFont.setPointSizeF(9.0);
        QStringList families{
            QStringLiteral("Microsoft YaHei"),
            QStringLiteral("Microsoft YaHei UI"),
            QStringLiteral("PingFang SC"),
            QStringLiteral("Segoe UI"),
            QStringLiteral("sans-serif")
        };
        uiFont.setFamilies(families);
        QApplication::setFont(uiFont);
    }

    qApp->setStyleSheet(QString::fromUtf8(kGlobalDarkQss));

    QString cfgErr;
    Config cfg = Config::loadOrCreateDefault(&cfgErr);
    LocalTodoStore::setOverridePath(cfg.localTodoPath);

    auto *w = new TodoWidget(cfg, &createBackend);

    // Only fall back to a default top-right placement when the config has
    // no remembered geometry — otherwise the constructor's restore wins.
    if (!cfg.windowGeometry.isValid()) {
        if (auto *scr = QGuiApplication::primaryScreen()) {
            const QRect g = scr->availableGeometry();
            w->move(g.right() - w->width() - 24, g.top() + 60);
        }
    }
    w->show();

    // First-run / unconfigured: guide the user straight into settings.
    if (!cfg.isConfigured()) {
        QString msg = cfgErr.isEmpty()
            ? QStringLiteral("欢迎使用 MTodo！请先配置日程后台账号。")
            : cfgErr + "\n\n现在打开设置窗口进行配置。";
        QMessageBox::information(w, "MTodo", msg);
        QMetaObject::invokeMethod(w, "openSettings", Qt::QueuedConnection);
    }

    return app.exec();
}
