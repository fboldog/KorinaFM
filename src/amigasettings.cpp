// SPDX-FileCopyrightText: 2026 Ferenc Boldog
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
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

// A program given as itself, or as a folder holding it: a venv (bin/), the folder it is
// in, or a source checkout with its venv in .venv.
QString resolveTool(const QString &setting, const QString &program)
{
    const QString path = setting.trimmed();
    if (path.isEmpty()) {
        return QStandardPaths::findExecutable(program);
    }
    if (QFileInfo(path).isDir()) {
        for (const QString &dir : {u"/bin/"_s, u"/"_s, u"/.venv/bin/"_s}) {
            if (const QString candidate = path + dir + program; isExecutableFile(candidate)) {
                return candidate;
            }
        }
        return {};
    }
    return isExecutableFile(path) ? path : QString();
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
    return resolveTool(setting, u"xdftool"_s);
}

QString AmigaSettings::amifuseSetting()
{
    KConfig config(u"korinafmrc"_s, KConfig::SimpleConfig);
    return group(config).readEntry("Amifuse", QString());
}

void AmigaSettings::setAmifuseSetting(const QString &pathOrFolder)
{
    KConfig config(u"korinafmrc"_s, KConfig::SimpleConfig);
    group(config).writeEntry("Amifuse", pathOrFolder);
}

QString AmigaSettings::resolveAmifuse(const QString &setting)
{
    return resolveTool(setting, u"amifuse"_s);
}

QString AmigaSettings::amifuse()
{
    if (qEnvironmentVariableIsSet("KORINAFM_AMIFUSE")) {
        return resolveAmifuse(qEnvironmentVariable("KORINAFM_AMIFUSE"));
    }
    return resolveAmifuse(amifuseSetting());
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

bool AmigaSettings::amifuseWritingAllowed()
{
    if (qEnvironmentVariableIsSet("KORINAFM_AMIFUSE_WRITE")) {
        return qEnvironmentVariableIntValue("KORINAFM_AMIFUSE_WRITE") != 0;
    }
    KConfig config(u"korinafmrc"_s, KConfig::SimpleConfig);
    const KConfigGroup amiga = group(config);
    return amiga.readEntry("AmifuseWrite", amiga.readEntry("AllowWriting", false));
}

void AmigaSettings::setAmifuseWritingAllowed(bool allowed)
{
    KConfig config(u"korinafmrc"_s, KConfig::SimpleConfig);
    group(config).writeEntry("AmifuseWrite", allowed);
}
