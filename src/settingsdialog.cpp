// SPDX-License-Identifier: GPL-3.0-or-later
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
    , m_xdftool(new KUrlRequester(this))
    , m_status(new QLabel(this))
    , m_allowWriting(new QCheckBox(i18n("Allow changes to disk images (copy into, delete, rename, new folder)"), this))
{
    setWindowTitle(i18n("Configure KorinaFM"));
    setAttribute(Qt::WA_DeleteOnClose);

    auto *amiga = new QGroupBox(i18n("Amiga disk images"), this);
    auto *intro = new QLabel(i18n("Disk images (.adf, .adz) can always be browsed. Changing them and creating new ones "
                                  "uses <b>xdftool</b> from <a href=\"https://github.com/cnvogelg/amitools\">amitools</a>, "
                                  "for example installed with <tt>pip install amitools</tt> in a Python venv."),
                             amiga);
    intro->setWordWrap(true);
    intro->setOpenExternalLinks(true);

    m_xdftool->setMode(KFile::File | KFile::Directory | KFile::ExistingOnly | KFile::LocalOnly);
    m_xdftool->setPlaceholderText(i18n("Search PATH"));
    m_xdftool->setToolTip(i18n("The xdftool program, or the folder of the Python venv it is installed in"));
    m_xdftool->setText(AmigaSettings::xdftoolSetting());
    m_status->setWordWrap(true);
    m_status->setTextInteractionFlags(Qt::TextSelectableByMouse);

    m_allowWriting->setChecked(AmigaSettings::writingAllowed());
    auto *warning = new QLabel(i18n("Changes are written straight into the image file. Keep copies of disks you care about."), amiga);
    warning->setWordWrap(true);
    warning->setEnabled(false);

    auto *form = new QFormLayout;
    form->addRow(i18n("xdftool:"), m_xdftool);
    form->addRow(QString(), m_status);
    auto *amigaLayout = new QVBoxLayout(amiga);
    amigaLayout->addWidget(intro);
    amigaLayout->addLayout(form);
    amigaLayout->addWidget(m_allowWriting);
    amigaLayout->addWidget(warning);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &SettingsDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &SettingsDialog::reject);

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(amiga);
    layout->addStretch();
    layout->addWidget(buttons);

    // Check the tool while typing, after a short pause.
    auto *delay = new QTimer(this);
    delay->setSingleShot(true);
    delay->setInterval(400);
    connect(delay, &QTimer::timeout, this, &SettingsDialog::checkXdftool);
    connect(m_xdftool, &KUrlRequester::textChanged, delay, qOverload<>(&QTimer::start));
    checkXdftool();

    resize(560, sizeHint().height());
}

void SettingsDialog::checkXdftool()
{
    if (m_check) {
        m_check->disconnect(this);
        m_check->kill();
        m_check->deleteLater();
        m_check = nullptr;
    }
    const QString setting = m_xdftool->text().trimmed();
    const QString tool = AmigaSettings::resolveXdftool(setting);
    if (tool.isEmpty()) {
        m_status->setText(setting.isEmpty() ? i18n("✗ xdftool was not found in PATH.") : i18n("✗ No xdftool there."));
        return;
    }
    // Run it once, so a broken venv shows up here rather than on the first copy.
    m_status->setText(i18n("Checking %1…", tool));
    m_check = new QProcess(this);
    m_check->setProcessChannelMode(QProcess::MergedChannels);
    connect(m_check, &QProcess::finished, this, [this, tool](int exitCode, QProcess::ExitStatus status) {
        const QString output = QString::fromUtf8(m_check->readAll());
        if (status == QProcess::NormalExit && exitCode == 0 && output.contains(u"usage"_s, Qt::CaseInsensitive)) {
            m_status->setText(i18n("✓ Using %1", tool));
        } else {
            m_status->setText(i18n("✗ %1 does not run: %2", tool, output.trimmed().section(u'\n', -1)));
        }
        m_check->deleteLater();
        m_check = nullptr;
    });
    connect(m_check, &QProcess::errorOccurred, this, [this, tool](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            m_status->setText(i18n("✗ %1 does not start: %2", tool, m_check->errorString()));
            m_check->deleteLater();
            m_check = nullptr;
        }
    });
    m_check->start(tool, {u"--help"_s});
}

void SettingsDialog::accept()
{
    AmigaSettings::setXdftoolSetting(m_xdftool->text().trimmed());
    AmigaSettings::setWritingAllowed(m_allowWriting->isChecked());
    QDialog::accept();
}
