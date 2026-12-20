// SPDX-FileCopyrightText: 2026 Ferenc Boldog
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
#pragma once

#include <KFileItem>
#include <QPointer>
#include <QUrl>
#include <QWidget>

class DirView;
class KConfigGroup;
class KDirModel;
class KDirSortFilterProxyModel;
class KFilePlacesModel;
class KJob;
class KUrlNavigator;
class QLabel;

/*
 * One side of the window: a path bar (KUrlNavigator), the file list and a status line.
 * Every location KIO can list works here, local or remote.
 */
class Pane : public QWidget
{
    Q_OBJECT

public:
    Pane(KFilePlacesModel *places, QWidget *parent = nullptr);

    QUrl url() const;
    // Shows url; once listed, puts the cursor on selectUrl (if given).
    void setUrl(const QUrl &url, const QUrl &selectUrl = {});
    // Mounted Amiga partitions this pane shows (or is opening), for MainWindow to keep.
    bool showsMount(const QString &mountPoint) const;
    void selectUrlWhenListed(const QUrl &url);

    void goUp();
    void goBack();
    void goForward();
    void goHome();
    void reload();
    void editLocation();
    // Browses the current item even when Enter would open it in a program: a disk image,
    // a docx or other document built on an archive. Folders are entered as usual.
    void stepIntoCurrent();
    // Shows item here as Ctrl+Down would: a folder, archive, disk image or document is
    // browsed; another file is shown in its folder with the cursor on it.
    void stepInto(const KFileItem &item);

    void setActive(bool active);
    bool isActive() const;
    void focusView();

    // Marked items, or the item under the cursor when nothing is marked.
    KFileItemList targetItems() const;
    KFileItem currentItem() const;
    void selectAll();
    void clearSelection();
    void invertSelection();

    void setShowHiddenFiles(bool show);

    void saveState(KConfigGroup &group) const;
    void restoreState(const KConfigGroup &group);

    DirView *view() const
    {
        return m_view;
    }

Q_SIGNALS:
    void activated(Pane *pane);
    void urlChanged(const QUrl &url);
    void contextMenuRequested(const QPoint &globalPos, bool onItem);

private:
    // setUrl() without the amifuse:/ step.
    void showUrl(const QUrl &url, const QUrl &selectUrl);
    // amifuse:/ partitions are mounted first (by the worker), then shown as the local
    // folder they are mounted on, so history and the path bar hold that folder.
    void resolveAmifuse(const QUrl &url, const QUrl &selectUrl);
    void openUrlInModel(const QUrl &url);
    void openIndex(const QModelIndex &index, bool external);
    void openItem(const KFileItem &item, bool external);
    void browseArchive(const QUrl &localUrl, const QString &protocol);
    void setFilter(const QString &filter);
    void applyPendingSelection();
    void ensureCursor();
    void updateStatus();
    void handleDrop(QDropEvent *event, const QModelIndex &target);
    KFileItem itemAt(const QModelIndex &proxyIndex) const;

    KUrlNavigator *m_navigator;
    DirView *m_view;
    KDirModel *m_model;
    KDirSortFilterProxyModel *m_proxy;
    QLabel *m_filterLabel;
    QLabel *m_statusLabel;
    QString m_filter;
    QUrl m_pendingSelect;
    QPointer<KJob> m_resolving; // amifuse:/ stat in progress
    bool m_active = false;
    bool m_settingUrl = false; // in setUrl: the navigator's activation is not the user's
};
