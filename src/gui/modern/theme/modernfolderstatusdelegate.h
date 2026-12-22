/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#pragma once

#include "folderstatusdelegate.h"

namespace OCC::Modern
{

/**
 * Folder list delegate of the account page in the modern style.
 *
 * Keeps FolderStatusDelegate's sizes and hit areas and only changes how rows are drawn:
 * soft hover cards, the sync state with a rounded progress bar, tinted message boxes,
 * an outlined "Add Folder Sync Connection" button and Fluent folder icons for subfolders.
 */
class ModernFolderStatusDelegate : public FolderStatusDelegate
{
    Q_OBJECT

public:
    using FolderStatusDelegate::FolderStatusDelegate;

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override;
    bool editorEvent(QEvent *event, QAbstractItemModel *model, const QStyleOptionViewItem &option, const QModelIndex &index) override;

protected:
    void initStyleOption(QStyleOptionViewItem *option, const QModelIndex &index) const override;

private:
    QPersistentModelIndex _pressedAddButton;
    QPoint _mousePosition;
};

}
