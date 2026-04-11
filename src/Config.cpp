#include "Config.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUrl>
#include <QSettings>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QSysInfo>
#include <QGuiApplication>
#include <QPalette>
#include <QProcessEnvironment>

QString Config::defaultPath() {
    QString home = QDir::homePath();
    return home + "/.mtodo/config.json";
}

// Derive a simple per-machine key from hostname + username. Not real
// encryption — just a stable obfuscation so the on-disk password isn't
// casually readable by anything that dumps config.json. A determined
// attacker with code access on this machine can still recover the value,
// but that's out of scope for a local productivity tool.
static QByteArray machineKey() {
    const QString user =
        QProcessEnvironment::systemEnvironment().value(QStringLiteral("USERNAME"),
            QProcessEnvironment::systemEnvironment().value(QStringLiteral("USER")));
    const QString seed = QSysInfo::machineHostName() + QLatin1Char('|') +
                         user + QLatin1String("|mtodo-pw-obfuscation-v1");
    return QCryptographicHash::hash(seed.toUtf8(), QCryptographicHash::Sha256);
}

static const char kObfPrefix[] = "obf:";

static QString obfuscate(const QString &plain) {
    if (plain.isEmpty()) return QString();
    const QByteArray key = machineKey();
    const QByteArray data = plain.toUtf8();
    QByteArray out(data.size(), 0);
    for (int i = 0; i < data.size(); ++i) {
        out[i] = char(quint8(data[i]) ^ quint8(key[i % key.size()]));
    }
    return QString::fromLatin1(kObfPrefix) +
           QString::fromLatin1(out.toBase64());
}

static QString deobfuscate(const QString &stored) {
    if (stored.isEmpty()) return QString();
    if (!stored.startsWith(QLatin1String(kObfPrefix))) {
        // Legacy plaintext value — accept as-is so existing configs work.
        return stored;
    }
    const QByteArray data =
        QByteArray::fromBase64(stored.mid(int(sizeof(kObfPrefix) - 1)).toLatin1());
    const QByteArray key = machineKey();
    if (data.isEmpty() || key.isEmpty()) return QString();
    QByteArray out(data.size(), 0);
    for (int i = 0; i < data.size(); ++i) {
        out[i] = char(quint8(data[i]) ^ quint8(key[i % key.size()]));
    }
    return QString::fromUtf8(out);
}

Config Config::loadOrCreateDefault(QString *errorOut) {
    Config cfg;
    const QString path = defaultPath();
    QFile f(path);
    if (!f.exists()) {
        QDir().mkpath(QFileInfo(path).absolutePath());
        QJsonObject obj{
            {"backend", "kodbox"},
            {"baseUrl", "http://your-kodbox-host"},
            {"username", ""},
            {"password", ""},
            {"refreshSeconds", 300},
            {"themeMode", "dark"}
        };
        if (f.open(QIODevice::WriteOnly)) {
            f.write(QJsonDocument(obj).toJson());
            f.close();
        }
        if (errorOut) *errorOut = QStringLiteral("配置文件已创建，请填写后重启: %1").arg(path);
        return cfg;
    }
    if (!f.open(QIODevice::ReadOnly)) {
        if (errorOut) *errorOut = QStringLiteral("无法读取配置: %1").arg(path);
        return cfg;
    }
    const auto doc = QJsonDocument::fromJson(f.readAll());
    f.close();
    if (!doc.isObject()) {
        if (errorOut) *errorOut = QStringLiteral("配置格式无效: %1").arg(path);
        return cfg;
    }
    const auto o = doc.object();
    cfg.backend = o.value("backend").toString("kodbox");
    cfg.baseUrl = o.value("baseUrl").toString();
    cfg.username = o.value("username").toString();
    cfg.password = deobfuscate(o.value("password").toString());
    cfg.refreshSeconds = o.value("refreshSeconds").toInt(300);
    cfg.themeMode = o.value("themeMode").toString(
        o.value("dark").toBool(true) ? "dark" : "light");
    // Resolve to bool.
    if (cfg.themeMode == "system") {
#ifdef Q_OS_WIN
        // Windows 10+: read the AppsUseLightTheme registry key.
        QSettings reg("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\"
                       "CurrentVersion\\Themes\\Personalize",
                       QSettings::NativeFormat);
        cfg.dark = (reg.value("AppsUseLightTheme", 0).toInt() == 0);
#else
        // Cross-platform fallback: check palette brightness.
        const auto bg = QGuiApplication::palette().color(QPalette::Window);
        cfg.dark = (bg.lightnessF() < 0.5);
#endif
    } else {
        cfg.dark = (cfg.themeMode != "light");
    }
    cfg.autoStart = o.value("autoStart").toBool(false);
    cfg.retainDays = qBound(1, o.value("retainDays").toInt(30), 30);
    cfg.localTodoPath = o.value("localTodoPath").toString();
    cfg.deepseekApiKey = deobfuscate(o.value("deepseekApiKey").toString());
    cfg.wasMinimized = o.value("wasMinimized").toBool(false);
    cfg.dockEdge = o.value("dockEdge").toInt(0);
    if (o.contains("windowGeometry")) {
        const auto wg = o.value("windowGeometry").toObject();
        cfg.windowGeometry = QRect(
            wg.value("x").toInt(),
            wg.value("y").toInt(),
            wg.value("width").toInt(300),
            wg.value("height").toInt(400));
    }
    return cfg;
}

bool Config::save(QString *errorOut) const {
    const QString path = defaultPath();
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (errorOut) *errorOut = QStringLiteral("无法写入配置: %1").arg(path);
        return false;
    }
    QJsonObject obj{
        {"backend", backend},
        {"baseUrl", baseUrl},
        {"username", username},
        {"password", obfuscate(password)},
        {"refreshSeconds", refreshSeconds},
        {"themeMode", themeMode},
        {"autoStart", autoStart},
        {"retainDays", retainDays},
        {"localTodoPath", localTodoPath},
        {"deepseekApiKey", obfuscate(deepseekApiKey)},
        {"wasMinimized", wasMinimized},
        {"dockEdge", dockEdge}
    };
    if (windowGeometry.isValid()) {
        QJsonObject wg{
            {"x", windowGeometry.x()},
            {"y", windowGeometry.y()},
            {"width", windowGeometry.width()},
            {"height", windowGeometry.height()}
        };
        obj["windowGeometry"] = wg;
    }
    f.write(QJsonDocument(obj).toJson());
    f.close();
    return true;
}

void Config::applyAutoStart(bool enable) {
#ifdef Q_OS_WIN
    QSettings s(QStringLiteral(
                    "HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\"
                    "CurrentVersion\\Run"),
                QSettings::NativeFormat);
    if (enable) {
        QString path = QCoreApplication::applicationFilePath();
        path.replace(QLatin1Char('/'), QLatin1Char('\\'));
        s.setValue(QStringLiteral("MTodo"),
                   QStringLiteral("\"") + path + QStringLiteral("\""));
    } else {
        s.remove(QStringLiteral("MTodo"));
    }
#else
    Q_UNUSED(enable);
#endif
}

bool Config::isConfigured() const {
    if (backend.isEmpty()) return false;
    if (backend == "kodbox") {
        if (username.isEmpty() || password.isEmpty()) return false;
        const QString placeholder = "http://your-kodbox-host";
        if (baseUrl.isEmpty() || baseUrl == placeholder) return false;
        const QUrl u(baseUrl);
        if (!u.isValid() || u.host().isEmpty()) return false;
        const QString scheme = u.scheme().toLower();
        if (scheme != "http" && scheme != "https") return false;
        return true;
    }
    return false;
}
