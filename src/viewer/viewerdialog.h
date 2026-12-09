// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <KFileItem>
#include <QDialog>

namespace KTextEditor
{
class Document;
}

/*
 * F3 quick viewer: read-only text (through KTextEditor, so remote files work too)
 * and images. Other types are opened in their default application instead.
 */
class ViewerDialog : public QDialog
{
    Q_OBJECT

public:
    // Returns false (and shows nothing) when the item can't be viewed here.
    static bool view(const KFileItem &item, QWidget *parent);

private:
    ViewerDialog(const KFileItem &item, bool image, QWidget *parent);

    KTextEditor::Document *m_document = nullptr;
};
