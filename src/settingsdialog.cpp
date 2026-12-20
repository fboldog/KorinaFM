// SPDX-FileCopyrightText: 2026 Ferenc Boldog
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
#include "settingsdialog.h"
#include "amigasettings.h"

#include <KFile>
#include <KLocalizedString>
#include <KUrlRequester>

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QProcess>
#include <QTimer>
#include <QVBoxLayout>

using namespace Qt::StringLiterals;

SettingsDialog::SettingsDialog(QWidget *parent)
    : QDialog(parent)
    , m_allowWriting(new QCheckBox(i18n("Allow changes to floppy images with xdftool (copy into, delete, rename, new folder)"), this))
    , m_amifuseWriting(new QCheckBox(i18n("Mount disks with AmiFUSE in write mode (hard disk images, PFS/SFS floppies, CF and SD cards)"), this))
{
    setWindowTitle(i18n("Configure KorinaFM"));
    setAttribute(Qt::WA_DeleteOnClose);

    auto *amiga = new QGroupBox(i18n("Amiga disk images"), this);
    auto *intro = new QLabel(i18n("Floppy images (.adf, .adz) can always be browsed. Changing them and creating new ones "
                                  "uses <b>xdftool</b> from <a href=\"https://github.com/cnvogelg/amitools\">amitools</a>, "
                                  "for example installed with <tt>pip install amitools</tt> in a Python venv.<br><br>"
                                  "Hard disk images (.hdf) and disks with other file systems (PFS, SFS) are opened with "
                                  "<a href=\"https://github.com/reinauer/AmiFUSE\">AmiFUSE</a>, which mounts them with the "
                                  "real Amiga file system. Give its program, venv or source folder."),
                             amiga);
    intro->setWordWrap(true);
    intro->setOpenExternalLinks(true);

    m_xdftool.program = u"xdftool"_s;
    m_xdftool.resolve = AmigaSettings::resolveXdftool;
    m_xdftool.checkArguments = {u"--help"_s};
    setupField(m_xdftool, AmigaSettings::xdftoolSetting(), i18n("The xdftool program, or the folder of the Python venv it is installed in"));
    m_amifuse.program = u"amifuse"_s;
    m_amifuse.resolve = AmigaSettings::resolveAmifuse;
    m_amifuse.checkArguments = {u"--version"_s};
    setupField(m_amifuse,
               AmigaSettings::amifuseSetting(),
               i18n("The amifuse program, the folder of the Python venv it is installed in, or an AmiFUSE source folder with its .venv"));

    m_allowWriting->setChecked(AmigaSettings::writingAllowed());
    m_amifuseWriting->setChecked(AmigaSettings::amifuseWritingAllowed());
    m_amifuseWriting->setToolTip(i18n("Applies the next time a partition is opened; one already open is mounted again when nothing uses it."));
    auto *warning = new QLabel(i18n("Changes are written straight into the image file or the card. Keep copies of disks you care about."), amiga);
    warning->setWordWrap(true);
    warning->setEnabled(false);

    auto *form = new QFormLayout;
    form->addRow(i18n("xdftool:"), m_xdftool.path);
    form->addRow(QString(), m_xdftool.status);
    form->addRow(i18n("AmiFUSE:"), m_amifuse.path);
    form->addRow(QString(), m_amifuse.status);
    auto *amigaLayout = new QVBoxLayout(amiga);
    amigaLayout->addWidget(intro);
    amigaLayout->addLayout(form);
    amigaLayout->addWidget(m_allowWriting);
    amigaLayout->addWidget(m_amifuseWriting);
    amigaLayout->addWidget(warning);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &SettingsDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &SettingsDialog::reject);

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(amiga);
    layout->addStretch();
    layout->addWidget(buttons);

    resize(600, sizeHint().height());
}

void SettingsDialog::setupField(ToolField &field, const QString &setting, const QString &toolTip)
{
    field.path = new KUrlRequester(this);
    field.path->setMode(KFile::File | KFile::Directory | KFile::ExistingOnly | KFile::LocalOnly);
    field.path->setPlaceholderText(i18n("Search PATH"));
    field.path->setToolTip(toolTip);
    field.path->setText(setting);
    field.status = new QLabel(this);
    field.status->setWordWrap(true);
    field.status->setTextInteractionFlags(Qt::TextSelectableByMouse);

    // Check the tool while typing, after a short pause.
    auto *delay = new QTimer(this);
    delay->setSingleShot(true);
    delay->setInterval(400);
    connect(delay, &QTimer::timeout, this, [this, &field] {
        checkTool(field);
    });
    connect(field.path, &KUrlRequester::textChanged, delay, qOverload<>(&QTimer::start));
    checkTool(field);
}

void SettingsDialog::checkTool(ToolField &field)
{
    if (field.check) {
        field.check->disconnect(this);
        field.check->kill();
        field.check->deleteLater();
        field.check = nullptr;
    }
    const QString setting = field.path->text().trimmed();
    const QString tool = field.resolve(setting);
    if (tool.isEmpty()) {
        field.status->setText(setting.isEmpty() ? i18n("✗ %1 was not found in PATH.", field.program) : i18n("✗ No %1 there.", field.program));
        return;
    }
    // Run it once, so a broken venv shows up here rather than on first use.
    field.status->setText(i18n("Checking %1…", tool));
    auto *check = new QProcess(this);
    field.check = check;
    check->setProcessChannelMode(QProcess::MergedChannels);
    connect(check, &QProcess::finished, this, [&field, check, tool](int exitCode, QProcess::ExitStatus status) {
        const QString output = QString::fromUtf8(check->readAll()).trimmed();
        if (status == QProcess::NormalExit && exitCode == 0) {
            field.status->setText(i18n("✓ Using %1", tool));
        } else {
            field.status->setText(i18n("✗ %1 does not run: %2", tool, output.section(u'\n', -1)));
        }
        check->deleteLater();
        field.check = nullptr;
    });
    connect(check, &QProcess::errorOccurred, this, [&field, check, tool](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            field.status->setText(i18n("✗ %1 does not start: %2", tool, check->errorString()));
            check->deleteLater();
            field.check = nullptr;
        }
    });
    check->start(tool, field.checkArguments);
}

void SettingsDialog::accept()
{
    AmigaSettings::setXdftoolSetting(m_xdftool.path->text().trimmed());
    AmigaSettings::setAmifuseSetting(m_amifuse.path->text().trimmed());
    AmigaSettings::setWritingAllowed(m_allowWriting->isChecked());
    AmigaSettings::setAmifuseWritingAllowed(m_amifuseWriting->isChecked());
    QDialog::accept();
}
