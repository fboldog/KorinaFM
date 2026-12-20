// SPDX-FileCopyrightText: 2026 Ferenc Boldog
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
#pragma once

#include <QtPlugin>

class KFileItem;
class QWidget;

/*
 * The F3 viewer lives in a plugin (src/viewer/) so that KTextEditor and the ~20 libraries
 * behind it are not loaded at startup. ViewerLoader loads it in the background afterwards.
 */
class ViewerPlugin
{
public:
    virtual ~ViewerPlugin() = default;

    // Shows item in a viewer window. Returns false (and shows nothing) when the item
    // can't be viewed there; the caller then opens it in its default application.
    virtual bool view(const KFileItem &item, QWidget *parent) = 0;
};

#define ViewerPlugin_iid "org.kde.korinafm.ViewerPlugin/1"
Q_DECLARE_INTERFACE(ViewerPlugin, ViewerPlugin_iid)
