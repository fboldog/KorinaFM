// SPDX-FileCopyrightText: 2026 Ferenc Boldog
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
#pragma once

#include "amigamounts.h"

#include <KXmlGuiWindow>
#include <QUrl>

class KFilePlacesModel;
class KToggleAction;
class Pane;
class QSplitter;
class QTimer;

class MainWindow : public KXmlGuiWindow
{
    Q_OBJECT

public:
    explicit MainWindow(const QList<QUrl> &urls = {}, QWidget *parent = nullptr);

protected:
    bool queryClose() override;

private:
    void setupActions();
    QAction *createAction(const QString &name, const QString &text, const QString &icon, const QList<QKeySequence> &shortcuts, void (MainWindow::*slot)());
    void readSettings(const QList<QUrl> &urls);
    void saveSettings();

    Pane *activePane() const;
    Pane *otherPane() const;
    void setActivePane(Pane *pane);
    void updateWindowTitle();

    // Actions
    void switchPane();
    void swapPanes();
    void syncPanes();
    // Unmounts the Amiga partitions (AmiFUSE) that no pane shows, unless a file operation
    // is running; with all, every one (on quit).
    void unmountDisks(bool all);
    // The mounted partitions of the disk the pane is on or points at: a partition it shows,
    // a disk's or image's partition list, or a disk or image under the cursor.
    QList<AmigaMounts::Mount> amigaMountsAt(Pane *pane) const;
    // What Unmount Amiga Disk unmounts: the disk amigaMountsAt the active pane, or every
    // mounted one.
    QList<AmigaMounts::Mount> unmountTargets() const;
    // Names those disks in the action's text, or disables it when nothing is mounted.
    void updateUnmountAction();
    // Unmounts the unmountTargets, so a card can be pulled out; the panes leave them first.
    void unmountAmigaDisk();
    void addAmigaDisksPlace();
    void viewFile();
    void editFile();
    void copyFiles();
    void moveFiles();
    void renameFiles();
    void createFolder();
    void createDiskImage();
    void showSettings();
    void trashFiles();
    void deleteFiles();
    void showProperties();
    void openTerminal();
    void copyLocation();
    void selectAll();
    void selectNone();
    void invertSelection();
    void reload();
    void goUp();
    void goBack();
    void goForward();
    void goHome();
    void editLocation();
    void stepInto();
    // Ctrl+Left / Ctrl+Right: shows the item under the cursor in that pane.
    void openInPane(Pane *target);
    void openInLeftPane();
    void openInRightPane();
    void showCommandPalette();
    void showPlaces();
    void restoreFocusAfterPopup();
    void addPlace();
    void toggleHiddenFiles(bool show);
    void showContextMenu(Pane *pane, const QPoint &globalPos, bool onItem);

    KFilePlacesModel *m_places;
    QSplitter *m_splitter;
    Pane *m_left;
    Pane *m_right;
    Pane *m_active;
    QTimer *m_unmountTimer;
    KToggleAction *m_showHidden = nullptr;
};
