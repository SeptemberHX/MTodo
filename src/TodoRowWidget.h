#ifndef MTODO_TODOROWWIDGET_H
#define MTODO_TODOROWWIDGET_H

#include <QColor>
#include <QLabel>
#include <QMouseEvent>
#include <QString>
#include <QWidget>
#include <functional>

#include "TodoItem.h"

// QWidget subclass that forwards left-button double-clicks to a callback —
// used so that a double-click on a remote row opens the task's detail page.
class TodoRow : public QWidget {
public:
    using QWidget::QWidget;
    std::function<void()> onDoubleClick;

protected:
    void mouseDoubleClickEvent(QMouseEvent *e) override {
        if (e->button() == Qt::LeftButton && onDoubleClick) {
            onDoubleClick();
            e->accept();
            return;
        }
        QWidget::mouseDoubleClickEvent(e);
    }
};

// A QLabel that paints its text elided (ending with …) when narrower than
// the natural width. minimumSizeHint returns zero width so the surrounding
// layout is free to shrink it below the text width.
class ElideLabel : public QLabel {
public:
    using QLabel::QLabel;

    void setFullText(const QString &t);
    const QString &fullText() const { return fullText_; }

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    void resizeEvent(QResizeEvent *e) override;

private:
    void updateElided();
    QString fullText_;
};

// A small rounded pill that paints itself in a single antialiased QPainter
// path (no QSS rounded-border seams). Used as the count indicator in the
// main window's header.
class CountBadge : public QWidget {
public:
    explicit CountBadge(QWidget *parent = nullptr);
    void setState(int count, const QColor &color);

protected:
    void paintEvent(QPaintEvent *) override;

private:
    int count_ = 0;
    QColor color_ = QColor(120, 128, 140, 220);
};

// Map priority 1..9 → title foreground color. `dark` selects the palette.
QColor priorityColorFor(int priority, bool dark = true);

// Render "HH:mm[-HH:mm]" or "全天" for a todo.
QString formatTimePart(const TodoItem &t);

// Build a row widget: [checkbox] [title / meta] [× delete, optional].
// `dark` controls the text palette. The caller wires the checkbox/title
// via findChild with "TodoRowCheck" / "TodoRowTitle" object names.
TodoRow *makeTodoRow(const TodoItem &t, bool dark = true,
                     std::function<void()> onDelete = nullptr);

#endif
