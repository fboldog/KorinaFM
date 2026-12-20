// SPDX-FileCopyrightText: 2026 Ferenc Boldog
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
#pragma once

#include <QTreeView>

/*
 * The file list of one pane.
 *
 * It separates the cursor (current index) from the selection, like classic
 * commander-style file managers: moving the cursor never changes the selection,
 * Space/Insert/Shift+arrows mark items. Key presses that need knowledge about the
 * listed items (open, go up, type-to-filter) are forwarded to the Pane as signals.
 */
class DirView : public QTreeView
{
    Q_OBJECT

public:
    explicit DirView(QWidget *parent = nullptr);

    void setActivePane(bool active);
    bool isActivePane() const
    {
        return m_active;
    }

    // Moves the cursor without touching the selection.
    void setCursorIndex(const QModelIndex &index);

    void invertSelection();

Q_SIGNALS:
    void openRequested(const QModelIndex &index, bool external);
    void enterRequested(const QModelIndex &index); // Right arrow: enter folders only
    void goUpRequested(); // Left arrow
    void backspacePressed();
    void escapePressed();
    void filterTyped(const QString &text);
    void focusReceived();
    void contextMenuRequested(const QPoint &globalPos, bool onItem);
    void dropped(QDropEvent *event, const QModelIndex &target);

protected:
    void keyPressEvent(QKeyEvent *event) override;
    void focusInEvent(QFocusEvent *event) override;
    void drawRow(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override;
    void contextMenuEvent(QContextMenuEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dragMoveEvent(QDragMoveEvent *event) override;
    void dropEvent(QDropEvent *event) override;

private:
    void moveCursorBy(CursorAction action, bool markCurrent);

    bool m_active = false;
};
