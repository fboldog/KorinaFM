// SPDX-FileCopyrightText: 2026 Ferenc Boldog
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
#include "viewerdialog.h"

#include "amigaicon.h"

#include <KIO/StoredTransferJob>
#include <KJobWidgets>
#include <KLocalizedString>
#include <KTextEditor/Document>
#include <KTextEditor/Editor>
#include <KTextEditor/View>

#include <QFormLayout>
#include <QGridLayout>
#include <QLabel>
#include <QMimeDatabase>
#include <QPainter>
#include <QPixmap>
#include <QScrollArea>
#include <QShortcut>
#include <QVBoxLayout>

#include <algorithm>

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

// Workbench icons. No MIME type covers them, and GNU Info manuals share the suffix,
// but those are text.
bool isAmigaIcon(const KFileItem &item, const QMimeType &mime)
{
    return item.name().endsWith(u".info"_s, Qt::CaseInsensitive) && !isText(mime);
}

QString typeName(AmigaIcon::Type type)
{
    switch (type) {
    case AmigaIcon::Type::Disk:
        return i18nc("Amiga icon type", "Disk");
    case AmigaIcon::Type::Drawer:
        return i18nc("Amiga icon type", "Drawer");
    case AmigaIcon::Type::Tool:
        return i18nc("Amiga icon type", "Tool");
    case AmigaIcon::Type::Project:
        return i18nc("Amiga icon type", "Project");
    case AmigaIcon::Type::Garbage:
        return i18nc("Amiga icon type", "Trashcan");
    case AmigaIcon::Type::Device:
        return i18nc("Amiga icon type", "Device");
    case AmigaIcon::Type::Kick:
        return i18nc("Amiga icon type", "Kickstart disk");
    case AmigaIcon::Type::AppIcon:
        return i18nc("Amiga icon type", "AppIcon");
    case AmigaIcon::Type::Unknown:
        break;
    }
    return {};
}

// An icon blown up with whole pixels, on the Workbench background.
QLabel *iconLabel(const QImage &image, const QColor &backdrop, QWidget *parent)
{
    const int scale = std::clamp(160 / std::max(image.width(), image.height()), 1, 4);
    const int margin = 8;
    QPixmap pixmap(image.size() * scale + QSize(2 * margin, 2 * margin));
    pixmap.fill(backdrop);
    QPainter painter(&pixmap);
    painter.drawImage(QRect(QPoint(margin, margin), image.size() * scale), image);
    painter.end();
    auto *label = new QLabel(parent);
    label->setPixmap(pixmap);
    label->setAlignment(Qt::AlignCenter);
    return label;
}

QWidget *iconPage(const AmigaIcon &icon)
{
    auto *page = new QWidget;
    auto *layout = new QVBoxLayout(page);

    auto *images = new QGridLayout;
    images->addWidget(new QLabel(i18nc("icon image", "Normal"), page), 0, 1, Qt::AlignCenter);
    images->addWidget(new QLabel(i18nc("icon image", "Selected"), page), 0, 2, Qt::AlignCenter);
    const std::pair<QString, QList<QImage>> kinds[] = {
        {i18nc("Amiga icon format", "Classic"), icon.classicImages()},
        {i18nc("Amiga icon format", "GlowIcon"), icon.glowImages()},
        {i18nc("Amiga icon format", "PNG"), icon.pngImages()},
    };
    int row = 1;
    for (const auto &[name, list] : kinds) {
        if (list.isEmpty()) {
            continue;
        }
        images->addWidget(new QLabel(name, page), row, 0, Qt::AlignRight | Qt::AlignVCenter);
        for (int i = 0; i < list.size(); ++i) {
            images->addWidget(iconLabel(list[i], icon.backdrop(), page), row, i + 1);
        }
        ++row;
    }
    auto *imageRow = new QHBoxLayout;
    imageRow->addStretch();
    imageRow->addLayout(images);
    imageRow->addStretch();
    layout->addLayout(imageRow);

    auto *details = new QFormLayout;
    const auto addDetail = [page, details](const QString &name, const QString &value) {
        if (value.isEmpty()) {
            return;
        }
        auto *label = new QLabel(value, page);
        label->setTextFormat(Qt::PlainText);
        label->setTextInteractionFlags(Qt::TextSelectableByMouse);
        details->addRow(name, label);
    };
    addDetail(i18nc("Amiga icon", "Type:"), typeName(icon.type()));
    addDetail(i18nc("Amiga icon", "Default tool:"), icon.defaultTool());
    addDetail(i18nc("Amiga icon", "Stack:"), icon.stackSize() > 0 ? QString::number(icon.stackSize()) : QString());
    addDetail(i18nc("Amiga icon", "Tool types:"), icon.toolTypes().join(u'\n'));
    layout->addLayout(details);
    layout->addStretch();
    return page;
}
}

bool ViewerDialog::view(const KFileItem &item, QWidget *parent)
{
    if (item.isNull() || item.isDir()) {
        return false;
    }
    const QMimeType mime = QMimeDatabase().mimeTypeForName(item.mimetype());
    Kind kind = Kind::Text;
    if (isAmigaIcon(item, mime)) {
        kind = Kind::AmigaIcon;
    } else if (isImage(mime)) {
        kind = Kind::Image;
    } else if (!isText(mime)) {
        return false;
    }
    auto *dialog = new ViewerDialog(item, kind, parent);
    dialog->show();
    return true;
}

ViewerDialog::ViewerDialog(const KFileItem &item, Kind kind, QWidget *parent)
    : QDialog(parent)
{
    setAttribute(Qt::WA_DeleteOnClose);
    setWindowTitle(item.text());
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);

    if (kind == Kind::AmigaIcon) {
        auto *loading = new QLabel(i18n("Loading…"), this);
        loading->setAlignment(Qt::AlignCenter);
        auto *scroll = new QScrollArea(this);
        scroll->setWidget(loading);
        scroll->setWidgetResizable(true);
        layout->addWidget(scroll);

        KIO::StoredTransferJob *job = KIO::storedGet(item.targetUrl(), KIO::NoReload, KIO::HideProgressInfo);
        KJobWidgets::setWindow(job, this);
        connect(job, &KJob::result, scroll, [scroll, loading, job] {
            AmigaIcon icon;
            QString error;
            if (job->error() || !icon.read(job->data(), &error)) {
                loading->setText(i18n("Cannot show this icon."));
                return;
            }
            scroll->setWidget(iconPage(icon)); // deletes the loading label
        });
    } else if (kind == Kind::Image) {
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
    QSize size(screen.width() * 4 / 5, screen.height() * 4 / 5);
    if (kind == Kind::AmigaIcon) { // a few small images and some text
        size = size.boundedTo(QSize(720, 560));
    }
    resize(size);
}
