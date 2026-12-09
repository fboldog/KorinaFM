// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QDialog>

class KUrlRequester;
class QCheckBox;
class QLabel;
class QProcess;

/*
 * Settings → Configure KorinaFM: where xdftool (amitools) is, and whether Amiga disk
 * images may be changed.
 */
class SettingsDialog : public QDialog
{
    Q_OBJECT

public:
    explicit SettingsDialog(QWidget *parent);

    void accept() override;

private:
    void checkXdftool();

    KUrlRequester *m_xdftool;
    QLabel *m_status;
    QCheckBox *m_allowWriting;
    QProcess *m_check = nullptr;
};
