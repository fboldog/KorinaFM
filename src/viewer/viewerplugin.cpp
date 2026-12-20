// SPDX-FileCopyrightText: 2026 Ferenc Boldog
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
#include "viewerplugin.h"
#include "viewerdialog.h"

#include <QObject>

class KorinaViewerPlugin : public QObject, public ViewerPlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID ViewerPlugin_iid)
    Q_INTERFACES(ViewerPlugin)

public:
    bool view(const KFileItem &item, QWidget *parent) override
    {
        return ViewerDialog::view(item, parent);
    }
};

#include "viewerplugin.moc"
