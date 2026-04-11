#ifndef MTODO_REMINDERTOAST_H
#define MTODO_REMINDERTOAST_H

#include <QWidget>

#include "TodoItem.h"

class QLabel;
class QPushButton;

// Custom frameless toast shown when a task's start time arrives. Offers
// three quick actions — mark done / snooze 10 min / open the task URL —
// instead of the plain system-tray balloon. Auto-dismisses after a few
// seconds of no interaction, and falls back on the main widget's tray
// icon if the system doesn't support our frosted window.
class ReminderToast : public QWidget {
    Q_OBJECT
public:
    explicit ReminderToast(const TodoItem &item, bool dark = true,
                          QWidget *parent = nullptr);

    // Opens the toast anchored at the bottom-right of the primary screen.
    void popup();

signals:
    void markDoneRequested();
    void snoozeRequested();
    void openRequested();

protected:
    void showEvent(QShowEvent *e) override;
    void paintEvent(QPaintEvent *e) override;
    void enterEvent(QEnterEvent *e) override;
    void leaveEvent(QEvent *e) override;

private:
    void buildUi();
    void startDismissTimer();

    TodoItem item_;
    bool dark_;
    class QTimer *dismissTimer_ = nullptr;
};

#endif
