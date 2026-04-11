#ifndef MTODO_CONFIG_H
#define MTODO_CONFIG_H

#include <QString>
#include <QRect>

struct Config {
    QString backend = "kodbox"; // future: other backends
    QString baseUrl;
    QString username;
    QString password;
    int refreshSeconds = 300;
    // "dark", "light", or "system" (follow OS theme).
    QString themeMode = "dark";
    // Resolved from themeMode at load time. True if dark is active.
    bool dark = true;

    // Auto-launch at Windows startup (registry Run entry).
    bool autoStart = false;

    // Optional override for the local-todo JSON file path. Empty = default
    // ~/.mtodo/local.json. Point this at a file inside a synced folder
    // (OneDrive / Dropbox / Syncthing / etc.) to share quick todos across
    // machines without any network code in this app.
    QString localTodoPath;

    // How many days to keep completed local todos before auto-purging (1–30).
    int retainDays = 30;

    // Optional DeepSeek API key used by the quick-add "AI" button to parse
    // free-form natural language into a structured todo. Empty = disabled.
    // Stored obfuscated at rest using the same key derivation as password.
    QString deepseekApiKey;

    // Remembered window form + placement — applied at next launch.
    QRect windowGeometry;      // expanded geometry
    bool  wasMinimized = false; // was collapsed to mini pill
    int   dockEdge = 0;        // 0=none, 1=left, 2=right, 3=top

    static QString defaultPath();
    static Config loadOrCreateDefault(QString *errorOut = nullptr);
    bool save(QString *errorOut = nullptr) const;
    bool isConfigured() const;

    // Apply the autoStart flag to the Windows registry Run key. No-op on
    // non-Windows platforms.
    static void applyAutoStart(bool enable);
};

#endif
