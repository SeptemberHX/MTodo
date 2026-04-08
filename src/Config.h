#ifndef MTODO_CONFIG_H
#define MTODO_CONFIG_H

#include <QString>

struct Config {
    QString backend = "kodbox"; // future: other backends
    QString baseUrl;
    QString username;
    QString password;
    int refreshSeconds = 300;
    bool dark = true;

    static QString defaultPath();
    static Config loadOrCreateDefault(QString *errorOut = nullptr);
    bool save(QString *errorOut = nullptr) const;
    bool isConfigured() const;
};

#endif
