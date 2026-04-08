#include "Config.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUrl>

QString Config::defaultPath() {
    QString home = QDir::homePath();
    return home + "/.mtodo/config.json";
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
            {"dark", true}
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
    cfg.password = o.value("password").toString();
    cfg.refreshSeconds = o.value("refreshSeconds").toInt(300);
    cfg.dark = o.value("dark").toBool(true);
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
        {"password", password},
        {"refreshSeconds", refreshSeconds},
        {"dark", dark}
    };
    f.write(QJsonDocument(obj).toJson());
    f.close();
    return true;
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
