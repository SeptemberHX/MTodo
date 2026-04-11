#ifndef MTODO_SETTINGSDIALOG_H
#define MTODO_SETTINGSDIALOG_H

#include <QDialog>
#include "Config.h"

class QComboBox;
class QLineEdit;
class QSpinBox;
class QStackedWidget;
class QCheckBox;

// Settings dialog for choosing backend + filling its account fields.
// Currently supports: kodbox. Add more pages under populateBackends().
class SettingsDialog : public QDialog {
    Q_OBJECT
public:
    explicit SettingsDialog(const Config &cfg, QWidget *parent = nullptr);
    Config result() const { return cfg_; }

protected:
    void showEvent(QShowEvent *e) override;
    void paintEvent(QPaintEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;

private slots:
    void onBackendChanged(int index);
    void onAccept();

private:
    void buildUi();
    void loadFromConfig();

    Config cfg_;

    QComboBox *backendCombo_ = nullptr;
    QStackedWidget *pages_ = nullptr;

    // KodBox page fields
    QLineEdit *kbBaseUrl_ = nullptr;
    QLineEdit *kbUser_ = nullptr;
    QLineEdit *kbPass_ = nullptr;

    // Common
    QSpinBox *refreshSpin_ = nullptr;
    QComboBox *themeCombo_ = nullptr;
    QCheckBox *autoStartCheck_ = nullptr;
    QLineEdit *localPathEdit_ = nullptr;
    QLineEdit *deepseekKeyEdit_ = nullptr;

    // Drag support on the title bar.
    QWidget *titleBar_ = nullptr;
    bool dragging_ = false;
    QPoint dragOffset_;
};

#endif
