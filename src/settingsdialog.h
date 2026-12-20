// SPDX-FileCopyrightText: 2026 Ferenc Boldog
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
#pragma once

#include <QDialog>

#include <functional>

class KUrlRequester;
class QCheckBox;
class QLabel;
class QProcess;

/*
 * Settings → Configure KorinaFM: where xdftool (amitools) and AmiFUSE are, and whether
 * Amiga disk images may be changed.
 */
class SettingsDialog : public QDialog
{
    Q_OBJECT

public:
    explicit SettingsDialog(QWidget *parent);

    void accept() override;

private:
    // A path field for a tool, with a line under it saying whether the tool runs.
    struct ToolField {
        QString program; // its name, e.g. xdftool
        KUrlRequester *path = nullptr;
        QLabel *status = nullptr;
        std::function<QString(const QString &)> resolve;
        QStringList checkArguments; // a harmless run that exits 0
        QProcess *check = nullptr;
    };

    void setupField(ToolField &field, const QString &setting, const QString &toolTip);
    void checkTool(ToolField &field);

    ToolField m_xdftool;
    ToolField m_amifuse;
    QCheckBox *m_allowWriting;
    QCheckBox *m_amifuseWriting;
};
