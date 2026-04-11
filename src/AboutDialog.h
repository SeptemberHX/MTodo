#ifndef MTODO_ABOUTDIALOG_H
#define MTODO_ABOUTDIALOG_H

#include <QDialog>

class AboutDialog : public QDialog {
    Q_OBJECT
public:
    explicit AboutDialog(bool dark = true, QWidget *parent = nullptr);

protected:
    void showEvent(QShowEvent *e) override;
    void paintEvent(QPaintEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;

private:
    void buildUi();

    bool dark_ = true;
    QWidget *titleBar_ = nullptr;
    bool dragging_ = false;
    QPoint dragOffset_;
};

#endif
