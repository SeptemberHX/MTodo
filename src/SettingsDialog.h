#ifndef MTODO_SETTINGSDIALOG_H
#define MTODO_SETTINGSDIALOG_H

#include <QDialog>
#include "Config.h"

class QComboBox;
class QLineEdit;
class QSpinBox;
class QStackedWidget;
class QCheckBox;
class QButtonGroup;

class SettingsDialog : public QDialog {
    Q_OBJECT
public:
    enum Page { GeneralPage = 0, AccountPage = 1, AboutPage = 2 };

    explicit SettingsDialog(const Config &cfg, QWidget *parent = nullptr,
                            int initialPage = GeneralPage);
    Config result() const { return cfg_; }

protected:
    void showEvent(QShowEvent *e) override;
    void reject() override;
    void paintEvent(QPaintEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;

private slots:
    void onAccept();

private:
    void buildUi();
    void loadFromConfig();
    QWidget *buildGeneralPage();
    QWidget *buildAccountPage();
    QWidget *buildAboutPage();

    Config cfg_;
    int initialPage_;

    QButtonGroup *navGroup_ = nullptr;
    QStackedWidget *contentStack_ = nullptr;

    // Account page
    QComboBox *backendCombo_ = nullptr;
    QStackedWidget *backendPages_ = nullptr;
    QLineEdit *kbBaseUrl_ = nullptr;
    QLineEdit *kbUser_ = nullptr;
    QLineEdit *kbPass_ = nullptr;

    // General page
    QSpinBox *refreshSpin_ = nullptr;
    QComboBox *themeCombo_ = nullptr;
    QSpinBox *retainSpin_ = nullptr;
    QCheckBox *autoStartCheck_ = nullptr;
    QLineEdit *localPathEdit_ = nullptr;
    QLineEdit *deepseekKeyEdit_ = nullptr;

    // Drag
    QWidget *titleBar_ = nullptr;
    bool dragging_ = false;
    QPoint dragOffset_;
};

#endif
