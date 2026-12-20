// SPDX-FileCopyrightText: 2026 Ferenc Boldog
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
#pragma once

#include <KFileItem>
#include <QDialog>

namespace KTextEditor
{
class Document;
}

/*
 * F3 quick viewer: read-only text (through KTextEditor, so remote files work too),
 * images and AmigaOS icons (.info files). Other types are opened in their default
 * application instead.
 */
class ViewerDialog : public QDialog
{
    Q_OBJECT

public:
    // Returns false (and shows nothing) when the item can't be viewed here.
    static bool view(const KFileItem &item, QWidget *parent);

private:
    enum class Kind {
        Text,
        Image,
        AmigaIcon,
    };

    ViewerDialog(const KFileItem &item, Kind kind, QWidget *parent);

    KTextEditor::Document *m_document = nullptr;
};
