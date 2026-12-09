// SPDX-License-Identifier: GPL-3.0-or-later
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
