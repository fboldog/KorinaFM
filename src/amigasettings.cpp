// SPDX-License-Identifier: GPL-3.0-or-later
#include "amigasettings.h"

#include <KConfig>
#include <KConfigGroup>

#include <QFileInfo>
#include <QStandardPaths>

using namespace Qt::StringLiterals;

namespace
{
KConfigGroup group(KConfig &config)
{
    return config.group(u"AmigaDisks"_s);
}

bool isExecutableFile(const QString &path)
{
    const QFileInfo info(path);
    return info.isFile() && info.isExecutable();
}
}

QString AmigaSettings::xdftoolSetting()
{
    KConfig config(u"korinafmrc"_s, KConfig::SimpleConfig);
    return group(config).readEntry("Xdftool", QString());
}

void AmigaSettings::setXdftoolSetting(const QString &pathOrFolder)
{
    KConfig config(u"korinafmrc"_s, KConfig::SimpleConfig);
    group(config).writeEntry("Xdftool", pathOrFolder);
}

QString AmigaSettings::resolveXdftool(const QString &setting)
{
    const QString path = setting.trimmed();
    if (path.isEmpty()) {
        return QStandardPaths::findExecutable(u"xdftool"_s);
    }
    if (QFileInfo(path).isDir()) {
        for (const QString &candidate : QStringList{path + u"/bin/xdftool"_s, path + u"/xdftool"_s}) {
            if (isExecutableFile(candidate)) {
                return candidate;
            }
        }
        return {};
    }
    return isExecutableFile(path) ? path : QString();
}

QString AmigaSettings::xdftool()
{
    if (qEnvironmentVariableIsSet("KORINAFM_XDFTOOL")) {
        return resolveXdftool(qEnvironmentVariable("KORINAFM_XDFTOOL"));
    }
    return resolveXdftool(xdftoolSetting());
}

bool AmigaSettings::writingAllowed()
{
    if (qEnvironmentVariableIsSet("KORINAFM_ADF_WRITE")) {
        return qEnvironmentVariableIntValue("KORINAFM_ADF_WRITE") != 0;
    }
    KConfig config(u"korinafmrc"_s, KConfig::SimpleConfig);
    return group(config).readEntry("AllowWriting", false);
}

void AmigaSettings::setWritingAllowed(bool allowed)
{
    KConfig config(u"korinafmrc"_s, KConfig::SimpleConfig);
    group(config).writeEntry("AllowWriting", allowed);
}
