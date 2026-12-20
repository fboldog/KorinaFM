// SPDX-FileCopyrightText: 2026 Ferenc Boldog
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
#include "dirview.h"

#include <QContextMenuEvent>
#include <QHeaderView>
#include <QKeyEvent>
#include <QMimeData>
#include <QPainter>
#include <QApplication>
#include <QStyledItemDelegate>

namespace
{
// Keeps every name at the same distance from its icon. Breeze (6.8) pads the text on the
// left only as far as the text leaves room, so a name that fills the column starts a few
// pixels further left than a short one. Text is shortened here to the width that still
// leaves Breeze its full padding.
class ElidingDelegate : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    // The width comes from option.rect at each paint, so resizing the window or a column
    // shortens or lengthens the names on the next repaint.
    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        m_painting = true;
        QStyledItemDelegate::paint(painter, option, index);
        m_painting = false;
    }

protected:
    void initStyleOption(QStyleOptionViewItem *option, const QModelIndex &index) const override
    {
        QStyledItemDelegate::initStyleOption(option, index);
        // Only when painting: sizeHint() (fitting a column to its contents) needs the full text.
        if (!m_painting || option->text.isEmpty()) {
            return;
        }
        const QWidget *widget = option->widget;
        const QStyle *style = widget ? widget->style() : QApplication::style();
        // The text area the style gives a short text, less the side margins QCommonStyle
        // removes again when it draws the text.
        QStyleOptionViewItem shortText = *option;
        shortText.text = QStringLiteral(" ");
        const int margin = style->pixelMetric(QStyle::PM_FocusFrameHMargin, option, widget) + 1;
        const int width = style->subElementRect(QStyle::SE_ItemViewItemText, &shortText, widget).width() - 2 * margin;
        option->text = option->fontMetrics.elidedText(option->text, option->textElideMode, width);
    }

private:
    mutable bool m_painting = false;
};
}

DirView::DirView(QWidget *parent)
    : QTreeView(parent)
{
    setRootIsDecorated(false);
    setItemsExpandable(false);
    setUniformRowHeights(true);
    setAllColumnsShowFocus(true);
    setSelectionMode(QAbstractItemView::ExtendedSelection);
    setSelectionBehavior(QAbstractItemView::SelectRows);
    setEditTriggers(QAbstractItemView::NoEditTriggers);
    setSortingEnabled(true);
    setAlternatingRowColors(false);
    setTextElideMode(Qt::ElideMiddle);
    setItemDelegate(new ElidingDelegate(this));

    setDragEnabled(true);
    setAcceptDrops(true);
    setDragDropMode(QAbstractItemView::DragDrop);
    setDropIndicatorShown(true);

    header()->setSectionsMovable(false);
    header()->setStretchLastSection(false);
}

void DirView::setActivePane(bool active)
{
    if (m_active == active) {
        return;
    }
    m_active = active;
    viewport()->update();
}

void DirView::setCursorIndex(const QModelIndex &index)
{
    if (!index.isValid()) {
        return;
    }
    selectionModel()->setCurrentIndex(index, QItemSelectionModel::NoUpdate);
    scrollTo(index);
}

void DirView::invertSelection()
{
    if (!model()) {
        return;
    }
    const int rows = model()->rowCount(rootIndex());
    if (rows == 0) {
        return;
    }
    const QItemSelection all(model()->index(0, 0, rootIndex()), model()->index(rows - 1, 0, rootIndex()));
    selectionModel()->select(all, QItemSelectionModel::Toggle | QItemSelectionModel::Rows);
}

void DirView::moveCursorBy(CursorAction action, bool markCurrent)
{
    const QModelIndex current = currentIndex();
    if (markCurrent && current.isValid()) {
        selectionModel()->select(current, QItemSelectionModel::Select | QItemSelectionModel::Rows);
    }
    const QModelIndex next = moveCursor(action, Qt::NoModifier);
    if (next.isValid()) {
        setCursorIndex(next);
    } else if (!current.isValid() && model() && model()->rowCount(rootIndex()) > 0) {
        setCursorIndex(model()->index(0, 0, rootIndex()));
    }
}

void DirView::keyPressEvent(QKeyEvent *event)
{
    const Qt::KeyboardModifiers mods = event->modifiers() & ~Qt::KeypadModifier;
    const bool shift = mods == Qt::ShiftModifier;
    const bool plain = mods == Qt::NoModifier;

    switch (event->key()) {
    case Qt::Key_Return:
    case Qt::Key_Enter:
        if (plain || shift) {
            Q_EMIT openRequested(currentIndex(), shift);
            return;
        }
        break;
    case Qt::Key_Right:
        if (plain) {
            Q_EMIT enterRequested(currentIndex());
            return;
        }
        break;
    case Qt::Key_Left:
        if (plain) {
            Q_EMIT goUpRequested();
            return;
        }
        break;
    case Qt::Key_Backspace:
        if (plain) {
            Q_EMIT backspacePressed();
            return;
        }
        break;
    case Qt::Key_Escape:
        if (plain) {
            Q_EMIT escapePressed();
            return;
        }
        break;
    case Qt::Key_Up:
    case Qt::Key_Down:
    case Qt::Key_PageUp:
    case Qt::Key_PageDown:
    case Qt::Key_Home:
    case Qt::Key_End:
        if (plain || shift) {
            static const QHash<int, CursorAction> actions{
                {Qt::Key_Up, MoveUp},
                {Qt::Key_Down, MoveDown},
                {Qt::Key_PageUp, MovePageUp},
                {Qt::Key_PageDown, MovePageDown},
                {Qt::Key_Home, MoveHome},
                {Qt::Key_End, MoveEnd},
            };
            moveCursorBy(actions.value(event->key()), shift);
            return;
        }
        break;
    case Qt::Key_Space:
    case Qt::Key_Insert:
        if (plain) {
            const QModelIndex current = currentIndex();
            if (current.isValid()) {
                selectionModel()->select(current, QItemSelectionModel::Toggle | QItemSelectionModel::Rows);
            }
            moveCursorBy(MoveDown, false);
            return;
        }
        break;
    default:
        break;
    }

    // Type-to-filter: any printable character without Ctrl/Alt/Meta.
    const QString text = event->text();
    if ((plain || shift) && !text.isEmpty() && text.at(0).isPrint()) {
        Q_EMIT filterTyped(text);
        return;
    }

    QTreeView::keyPressEvent(event);
}

void DirView::focusInEvent(QFocusEvent *event)
{
    QTreeView::focusInEvent(event);
    Q_EMIT focusReceived();
}

void DirView::drawRow(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    QTreeView::drawRow(painter, option, index);

    const QModelIndex current = currentIndex();
    if (!current.isValid() || current.row() != index.row() || current.parent() != index.parent()) {
        return;
    }

    // The cursor: a filled bar in the active pane, an outline in the inactive one.
    const QRect rect(0, option.rect.y(), viewport()->width(), option.rect.height());
    QColor color = palette().color(QPalette::Active, QPalette::Highlight);
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, false);
    if (m_active) {
        // A thin accent bar plus outline, so the cursor stays distinct from marked rows.
        QColor fill = color;
        fill.setAlpha(35);
        painter->fillRect(rect, fill);
        painter->setPen(QPen(color, 2));
        painter->drawRect(rect.adjusted(1, 1, -1, -1));
        painter->fillRect(QRect(rect.left(), rect.top(), 4, rect.height()), color);
    } else {
        color.setAlpha(140);
        painter->setPen(QPen(color, 1, Qt::DashLine));
        painter->drawRect(rect.adjusted(0, 0, -1, -1));
    }
    painter->restore();
}

void DirView::contextMenuEvent(QContextMenuEvent *event)
{
    if (event->reason() == QContextMenuEvent::Keyboard) {
        const QModelIndex current = currentIndex();
        QPoint pos = viewport()->rect().topLeft();
        if (current.isValid()) {
            pos = visualRect(current).bottomLeft();
        }
        Q_EMIT contextMenuRequested(viewport()->mapToGlobal(pos), current.isValid());
        return;
    }
    const QModelIndex index = indexAt(viewport()->mapFromGlobal(event->globalPos()));
    if (index.isValid()) {
        setCursorIndex(index);
        if (!selectionModel()->isSelected(index)) {
            selectionModel()->select(index, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        }
    } else {
        clearSelection();
    }
    Q_EMIT contextMenuRequested(event->globalPos(), index.isValid());
}

void DirView::dragEnterEvent(QDragEnterEvent *event)
{
    if (event->mimeData()->hasUrls()) {
        event->acceptProposedAction();
    } else {
        QTreeView::dragEnterEvent(event);
    }
}

void DirView::dragMoveEvent(QDragMoveEvent *event)
{
    if (event->mimeData()->hasUrls()) {
        event->acceptProposedAction();
    } else {
        QTreeView::dragMoveEvent(event);
    }
}

void DirView::dropEvent(QDropEvent *event)
{
    if (!event->mimeData()->hasUrls()) {
        QTreeView::dropEvent(event);
        return;
    }
    Q_EMIT dropped(event, indexAt(event->position().toPoint()));
    event->acceptProposedAction();
}
