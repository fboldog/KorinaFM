// SPDX-License-Identifier: GPL-3.0-or-later
#include "viewerdialog.h"

#include <KIO/StoredTransferJob>
#include <KJobWidgets>
#include <KLocalizedString>
#include <KTextEditor/Document>
#include <KTextEditor/Editor>
#include <KTextEditor/View>

#include <QLabel>
#include <QMimeDatabase>
#include <QPixmap>
#include <QScrollArea>
#include <QShortcut>
#include <QVBoxLayout>

using namespace Qt::StringLiterals;

namespace
{
bool isImage(const QMimeType &mime)
{
    return mime.name().startsWith(u"image/"_s) && !mime.inherits(u"image/svg+xml"_s);
}

bool isText(const QMimeType &mime)
{
    return mime.inherits(u"text/plain"_s);
}
}

bool ViewerDialog::view(const KFileItem &item, QWidget *parent)
{
    if (item.isNull() || item.isDir()) {
        return false;
    }
    const QMimeType mime = QMimeDatabase().mimeTypeForName(item.mimetype());
    const bool image = isImage(mime);
    if (!image && !isText(mime)) {
        return false;
    }
    auto *dialog = new ViewerDialog(item, image, parent);
    dialog->show();
    return true;
}

ViewerDialog::ViewerDialog(const KFileItem &item, bool image, QWidget *parent)
    : QDialog(parent)
{
    setAttribute(Qt::WA_DeleteOnClose);
    setWindowTitle(item.text());
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);

    if (image) {
        auto *label = new QLabel(this);
        label->setAlignment(Qt::AlignCenter);
        label->setText(i18n("Loading…"));
        auto *scroll = new QScrollArea(this);
        scroll->setWidget(label);
        scroll->setWidgetResizable(true);
        scroll->setAlignment(Qt::AlignCenter);
        layout->addWidget(scroll);

        KIO::StoredTransferJob *job = KIO::storedGet(item.targetUrl(), KIO::NoReload, KIO::HideProgressInfo);
        KJobWidgets::setWindow(job, this);
        connect(job, &KJob::result, label, [label, job] {
            QPixmap pixmap;
            if (job->error() || !pixmap.loadFromData(job->data())) {
                label->setText(i18n("Cannot show this image."));
                return;
            }
            const QSize available = label->size() - QSize(8, 8);
            if (pixmap.width() > available.width() || pixmap.height() > available.height()) {
                pixmap = pixmap.scaled(available, Qt::KeepAspectRatio, Qt::SmoothTransformation);
            }
            label->setPixmap(pixmap);
        });
    } else {
        KTextEditor::Editor *editor = KTextEditor::Editor::instance();
        m_document = editor->createDocument(this);
        KTextEditor::View *view = m_document->createView(this);
        layout->addWidget(view);
        m_document->setReadWrite(false);
        m_document->openUrl(item.targetUrl());
        view->setFocus();
    }

    for (const QKeySequence &key : {QKeySequence(Qt::Key_F3), QKeySequence(Qt::Key_Escape)}) {
        auto *shortcut = new QShortcut(key, this);
        shortcut->setContext(Qt::WindowShortcut);
        connect(shortcut, &QShortcut::activated, this, &QDialog::close);
    }

    const QSize screen = parent ? parent->window()->size() : QSize(1200, 900);
    resize(screen.width() * 4 / 5, screen.height() * 4 / 5);
}
