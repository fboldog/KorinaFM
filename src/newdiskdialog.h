// SPDX-FileCopyrightText: 2026 Ferenc Boldog
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
#pragma once

#include <QDialog>
#include <QUrl>

class QComboBox;
class QDialogButtonBox;
class QLabel;
class QLineEdit;

/*
 * File → New Amiga Disk Image: creates an empty, formatted .adf (or gzip'ed .adz) in a local
 * folder with xdftool.
 */
class NewDiskDialog : public QDialog
{
    Q_OBJECT

public:
    NewDiskDialog(const QString &folder, QWidget *parent);

Q_SIGNALS:
    void created(const QUrl &disk);

private:
    void create();
    void validate();

    QString m_folder;
    QLineEdit *m_fileName;
    QLineEdit *m_volumeName;
    QComboBox *m_fileSystem;
    QComboBox *m_size;
    QLabel *m_message;
    QDialogButtonBox *m_buttons;
};
