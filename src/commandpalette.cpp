// SPDX-FileCopyrightText: 2026 Ferenc Boldog
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
#include "commandpalette.h"

#include <QApplication>
#include <QKeyEvent>
#include <QLineEdit>
#include <QListWidget>
#include <QPainter>
#include <QStyledItemDelegate>
#include <QTimer>
#include <QVBoxLayout>

namespace
{
constexpr int EntryRole = Qt::UserRole + 1;
constexpr int HintRole = Qt::UserRole + 2;

// Draws the hint (shortcut / URL) right-aligned and dimmed.
class EntryDelegate : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        QStyledItemDelegate::paint(painter, option, index);
        const QString hint = index.data(HintRole).toString();
        if (hint.isEmpty()) {
            return;
        }
        painter->save();
        QColor color = option.palette.color(option.state & QStyle::State_Selected ? QPalette::HighlightedText : QPalette::Text);
        color.setAlphaF(0.6);
        painter->setPen(color);
        const QRect rect = option.rect.adjusted(0, 0, -10, 0);
        const QString elided = option.fontMetrics.elidedText(hint, Qt::ElideMiddle, rect.width() / 2);
        painter->drawText(rect, Qt::AlignRight | Qt::AlignVCenter, elided);
        painter->restore();
    }
};

bool isWordStart(const QString &text, int i)
{
    if (i == 0) {
        return true;
    }
    const QChar prev = text.at(i - 1);
    return !prev.isLetterOrNumber() || (prev.isLower() && text.at(i).isUpper());
}
}

CommandPalette::CommandPalette(const QString &placeholder, QList<PaletteEntry> entries, QWidget *parent)
    : QDialog(parent, Qt::Popup)
    , m_entries(std::move(entries))
    , m_search(new QLineEdit(this))
    , m_list(new QListWidget(this))
{
    setAttribute(Qt::WA_DeleteOnClose);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(6, 6, 6, 6);
    layout->setSpacing(4);
    layout->addWidget(m_search);
    layout->addWidget(m_list);

    m_search->setPlaceholderText(placeholder);
    m_search->setClearButtonEnabled(true);
    m_search->installEventFilter(this);
    m_list->setFocusPolicy(Qt::NoFocus);
    m_list->setUniformItemSizes(true);
    m_list->setItemDelegate(new EntryDelegate(m_list));
    m_list->setIconSize(QSize(16, 16));

    connect(m_search, &QLineEdit::textChanged, this, &CommandPalette::refilter);
    connect(m_list, &QListWidget::itemActivated, this, &CommandPalette::runCurrent);
    connect(m_list, &QListWidget::itemClicked, this, &CommandPalette::runCurrent);

    refilter();
}

void CommandPalette::popup()
{
    QWidget *window = parentWidget() ? parentWidget()->window() : nullptr;
    if (window) {
        const int width = qBound(420, window->width() / 2, 720);
        setFixedWidth(width);
        fitHeight();
        const QPoint topCenter = window->mapToGlobal(QPoint(window->width() / 2, 0));
        move(topCenter.x() - width / 2, topCenter.y() + 60);
    }
    show();
    m_search->setFocus();
}

int CommandPalette::fuzzyScore(const QString &query, const QString &text)
{
    if (query.isEmpty()) {
        return 0;
    }
    int score = 0;
    int ti = 0;
    int lastMatch = -2;
    for (const QChar qc : query) {
        if (qc.isSpace()) {
            continue;
        }
        const QChar lq = qc.toLower();
        bool found = false;
        for (; ti < text.size(); ++ti) {
            if (text.at(ti).toLower() == lq) {
                score += 1;
                if (ti == lastMatch + 1) {
                    score += 5; // consecutive
                }
                if (isWordStart(text, ti)) {
                    score += 8;
                }
                lastMatch = ti;
                ++ti;
                found = true;
                break;
            }
        }
        if (!found) {
            return -1;
        }
    }
    return score * 100 / (100 + text.size()); // shorter texts win ties
}

void CommandPalette::refilter()
{
    const QString query = m_search->text().trimmed();

    QList<std::pair<int, int>> matches; // score, entry index
    for (int i = 0; i < m_entries.size(); ++i) {
        const int score = fuzzyScore(query, m_entries.at(i).text);
        if (score >= 0) {
            matches.append({score, i});
        }
    }
    std::stable_sort(matches.begin(), matches.end(), [](const auto &a, const auto &b) {
        return a.first > b.first;
    });

    m_list->clear();
    for (const auto &[score, i] : std::as_const(matches)) {
        const PaletteEntry &entry = m_entries.at(i);
        auto *item = new QListWidgetItem(entry.icon, entry.text, m_list);
        item->setData(EntryRole, i);
        item->setData(HintRole, entry.hint);
    }
    m_list->setCurrentRow(0);
    fitHeight();
}

void CommandPalette::fitHeight()
{
    const int rowHeight = qMax(m_list->sizeHintForRow(0), fontMetrics().height() + 6);
    const int rows = qBound(1, m_list->count(), 14);
    m_list->setFixedHeight(rows * rowHeight + 2 * m_list->frameWidth());
    adjustSize();
}

void CommandPalette::runCurrent()
{
    QListWidgetItem *item = m_list->currentItem();
    if (!item) {
        return;
    }
    const auto run = m_entries.at(item->data(EntryRole).toInt()).run;
    close();
    // Run after the popup is gone so dialogs opened by the entry get focus.
    if (run) {
        QTimer::singleShot(0, qApp, run);
    }
}

bool CommandPalette::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_search && event->type() == QEvent::KeyPress) {
        auto *keyEvent = static_cast<QKeyEvent *>(event);
        switch (keyEvent->key()) {
        case Qt::Key_Up:
        case Qt::Key_Down:
        case Qt::Key_PageUp:
        case Qt::Key_PageDown:
            QApplication::sendEvent(m_list, event);
            return true;
        case Qt::Key_Return:
        case Qt::Key_Enter:
            runCurrent();
            return true;
        case Qt::Key_Escape:
            close();
            return true;
        default:
            break;
        }
    }
    return QDialog::eventFilter(watched, event);
}
