// SPDX-FileCopyrightText: 2026 Ferenc Boldog
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
#pragma once

#include <QDialog>
#include <QIcon>

#include <functional>

class QLineEdit;
class QListWidget;

struct PaletteEntry {
    QIcon icon;
    QString text;
    QString hint; // shortcut or URL, shown on the right
    std::function<void()> run;
};

/*
 * A popup with a search field over a list of entries, filtered with fuzzy matching.
 * Used for the command palette (all actions) and the places list.
 */
class CommandPalette : public QDialog
{
    Q_OBJECT

public:
    CommandPalette(const QString &placeholder, QList<PaletteEntry> entries, QWidget *parent);

    // Shows the palette near the top of parent's window; deletes itself when closed.
    void popup();

    // Score of query as a fuzzy subsequence of text; -1 when it doesn't match.
    static int fuzzyScore(const QString &query, const QString &text);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void refilter();
    void fitHeight();
    void runCurrent();

    QList<PaletteEntry> m_entries;
    QLineEdit *m_search;
    QListWidget *m_list;
};
