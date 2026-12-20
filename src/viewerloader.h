// SPDX-FileCopyrightText: 2026 Ferenc Boldog
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
#pragma once

#include <QObject>
#include <QPluginLoader>

class QThread;
class ViewerPlugin;

/*
 * Loads the F3 viewer plugin. preload() starts loading it (and KTextEditor with it) on a
 * background thread, so neither startup nor the first F3 has to wait for it.
 */
class ViewerLoader : public QObject
{
    Q_OBJECT

public:
    static ViewerLoader *instance();

    // Starts loading the plugin's libraries in the background; does nothing the second time.
    void preload();

    // The viewer; waits for a background load still running. nullptr if it can't be loaded.
    ViewerPlugin *viewer();

private:
    explicit ViewerLoader(QObject *parent);

    QPluginLoader m_loader;
    QThread *m_thread = nullptr;
    bool m_started = false;
    ViewerPlugin *m_viewer = nullptr;
};
