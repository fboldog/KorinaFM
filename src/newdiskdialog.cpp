// SPDX-FileCopyrightText: 2026 Ferenc Boldog
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
#include "newdiskdialog.h"
#include "amigasettings.h"

#include <KLocalizedString>

#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileInfo>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QProcess>
#include <QPushButton>

#include <archive.h>
#include <archive_entry.h>

using namespace Qt::StringLiterals;

namespace
{
// Writes data gzip-compressed to path, the way .adz files are (xdftool can't create those).
bool writeGzipped(const QString &path, const QByteArray &data)
{
    archive *a = archive_write_new();
    archive_write_add_filter_gzip(a);
    archive_write_set_format_raw(a);
    bool ok = archive_write_open_filename(a, QFile::encodeName(path).constData()) == ARCHIVE_OK;
    if (ok) {
        archive_entry *entry = archive_entry_new();
        archive_entry_set_pathname(entry, "disk");
        archive_entry_set_filetype(entry, AE_IFREG);
        archive_entry_set_size(entry, data.size());
        ok = archive_write_header(a, entry) == ARCHIVE_OK && archive_write_data(a, data.constData(), size_t(data.size())) == data.size();
        archive_entry_free(entry);
    }
    ok = archive_write_close(a) == ARCHIVE_OK && ok;
    archive_write_free(a);
    return ok;
}
}

NewDiskDialog::NewDiskDialog(const QString &folder, QWidget *parent)
    : QDialog(parent)
    , m_folder(folder)
    , m_fileName(new QLineEdit(u"Empty.adf"_s, this))
    , m_volumeName(new QLineEdit(u"Empty"_s, this))
    , m_fileSystem(new QComboBox(this))
    , m_size(new QComboBox(this))
    , m_message(new QLabel(this))
    , m_buttons(new QDialogButtonBox(QDialogButtonBox::Cancel, this))
{
    setWindowTitle(i18n("New Amiga Disk Image"));
    setAttribute(Qt::WA_DeleteOnClose);

    // xdftool's names for the DOS types.
    m_fileSystem->addItem(i18n("FFS (DOS\\1)"), u"ffs"_s);
    m_fileSystem->addItem(i18n("FFS, international (DOS\\3)"), u"ffs+intl"_s);
    m_fileSystem->addItem(i18n("FFS, long file names, AmigaOS 3.2 (DOS\\7)"), u"ffs+longname"_s);
    m_fileSystem->addItem(i18n("OFS, for Kickstart 1.x (DOS\\0)"), u"ofs"_s);
    m_size->addItem(i18n("Double density, 880 KB"), u"adf"_s);
    m_size->addItem(i18n("High density, 1.76 MB"), u"adf_hd"_s);
    m_fileName->setToolTip(i18n("Use .adz for a gzip-compressed image"));
    m_message->setWordWrap(true);

    QPushButton *createButton = m_buttons->addButton(i18n("Create"), QDialogButtonBox::AcceptRole);
    createButton->setIcon(QIcon::fromTheme(u"media-floppy"_s));
    createButton->setDefault(true);
    connect(m_buttons, &QDialogButtonBox::accepted, this, &NewDiskDialog::create);
    connect(m_buttons, &QDialogButtonBox::rejected, this, &NewDiskDialog::reject);
    connect(m_fileName, &QLineEdit::textChanged, this, &NewDiskDialog::validate);
    connect(m_volumeName, &QLineEdit::textChanged, this, &NewDiskDialog::validate);

    auto *form = new QFormLayout(this);
    form->addRow(i18n("In:"), new QLabel(QDir::toNativeSeparators(folder), this));
    form->addRow(i18n("File name:"), m_fileName);
    form->addRow(i18n("Volume name:"), m_volumeName);
    form->addRow(i18n("File system:"), m_fileSystem);
    form->addRow(i18n("Size:"), m_size);
    form->addRow(m_message);
    form->addRow(m_buttons);

    m_fileName->setFocus();
    m_fileName->setSelection(0, m_fileName->text().lastIndexOf(u'.'));
    validate();
}

void NewDiskDialog::validate()
{
    QString problem;
    const QString fileName = m_fileName->text().trimmed();
    const QString volume = m_volumeName->text().trimmed();
    if (AmigaSettings::xdftool().isEmpty()) {
        problem = i18n("Creating disk images needs xdftool from amitools. Set its path in Settings → Configure KorinaFM.");
    } else if (fileName.isEmpty() || fileName.contains(u'/')) {
        problem = i18n("Enter a file name.");
    } else if (QFileInfo::exists(QDir(m_folder).filePath(fileName))) {
        problem = i18n("%1 already exists.", fileName);
    } else if (volume.isEmpty() || volume.size() > 30 || volume.contains(u':') || volume.contains(u'/')) {
        problem = i18n("The volume name needs 1 to 30 characters, without “:” or “/”.");
    }
    m_message->setText(problem);
    m_message->setVisible(!problem.isEmpty());
    for (QAbstractButton *button : m_buttons->buttons()) {
        if (m_buttons->buttonRole(button) == QDialogButtonBox::AcceptRole) {
            button->setEnabled(problem.isEmpty());
        }
    }
}

void NewDiskDialog::create()
{
    const QString path = QDir(m_folder).filePath(m_fileName->text().trimmed());
    // A .adz is made as a plain image first, then compressed.
    const bool compress = path.endsWith(u".adz"_s, Qt::CaseInsensitive);
    const QString image = compress ? path + u".part"_s : path;
    const QString separator = u"+korinafm+"_s;
    const QStringList arguments{u"-s"_s, separator, image,
                                u"create"_s, u"type="_s + m_size->currentData().toString(),
                                separator,
                                u"format"_s, m_volumeName->text().trimmed(), m_fileSystem->currentData().toString()};
    auto *process = new QProcess(this);
    process->setProcessChannelMode(QProcess::MergedChannels);
    setEnabled(false);
    connect(process, &QProcess::finished, this, [this, process, path, image, compress](int exitCode, QProcess::ExitStatus status) {
        process->deleteLater();
        setEnabled(true);
        bool ok = status == QProcess::NormalExit && exitCode == 0 && QFileInfo::exists(image);
        if (ok && compress) {
            QFile plain(image);
            ok = plain.open(QIODevice::ReadOnly) && writeGzipped(path, plain.readAll());
            QFile::remove(image);
        }
        if (ok) {
            Q_EMIT created(QUrl::fromLocalFile(path));
            accept();
            return;
        }
        QFile::remove(image); // don't leave half an image behind
        QFile::remove(path);
        m_message->setText(i18n("xdftool could not create the disk: %1", QString::fromUtf8(process->readAll()).trimmed().section(u'\n', -1)));
        m_message->setVisible(true);
    });
    connect(process, &QProcess::errorOccurred, this, [this, process](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            process->deleteLater();
            setEnabled(true);
            m_message->setText(i18n("xdftool does not start: %1", process->errorString()));
            m_message->setVisible(true);
        }
    });
    process->start(AmigaSettings::xdftool(), arguments);
}
