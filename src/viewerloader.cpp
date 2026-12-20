// SPDX-FileCopyrightText: 2026 Ferenc Boldog
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
#include "viewerloader.h"
#include "viewerplugin.h"

#include <QCoreApplication>
#include <QDebug>
#include <QThread>

using namespace Qt::StringLiterals;

ViewerLoader::ViewerLoader(QObject *parent)
    : QObject(parent)
    // Searched for in the library paths: the Qt plugin folder when installed, and the
    // folder of the executable in the build tree (see main.cpp).
    , m_loader(u"korinafm/korinafm_viewer"_s)
{
}

ViewerLoader *ViewerLoader::instance()
{
    static ViewerLoader *loader = new ViewerLoader(qApp);
    return loader;
}

void ViewerLoader::preload()
{
    if (m_started) {
        return;
    }
    m_started = true;
    // Only the dlopen() happens on this thread: mapping and relocating the libraries.
    // Their load-time hooks that need the main thread (the KDE translation loaders) post
    // themselves to it, and the plugin object itself is created on the main thread in viewer().
    m_thread = QThread::create([this] {
        if (!m_loader.load()) {
            qWarning() << "Cannot load the viewer plugin:" << m_loader.errorString();
        }
    });
    m_thread->start(QThread::LowestPriority);
}

ViewerPlugin *ViewerLoader::viewer()
{
    if (m_viewer) {
        return m_viewer;
    }
    if (m_thread) {
        m_thread->wait();
        delete m_thread;
        m_thread = nullptr;
    }
    m_started = true;
    m_viewer = qobject_cast<ViewerPlugin *>(m_loader.instance());
    if (!m_viewer) {
        qWarning() << "Cannot load the viewer plugin:" << m_loader.errorString();
    }
    return m_viewer;
}
