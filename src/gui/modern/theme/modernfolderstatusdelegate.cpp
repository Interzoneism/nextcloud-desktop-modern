/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "modernfolderstatusdelegate.h"

#include "folderstatusmodel.h"
#include "modern/theme/folderrowpainter.h"
#include "modern/theme/settingsstyle.h"
#include "theme.h"

#include <QAbstractItemView>
#include <QGuiApplication>
#include <QMouseEvent>
#include <QPainter>

using namespace Qt::StringLiterals;

namespace OCC::Modern
{

namespace
{
constexpr auto subfolderIconSize = 20;

SettingsStyle::Palette currentPalette()
{
    return SettingsStyle::paletteFor(QGuiApplication::palette(), Theme::instance()->wizardHeaderBackgroundColor());
}

QRect fullWidthRow(const QStyleOptionViewItem &option)
{
    auto area = option.rect;
    const auto view = qobject_cast<const QAbstractItemView *>(option.widget);
    if (view) {
        area.setLeft(view->viewport()->rect().left());
        area.setWidth(view->viewport()->width());
    }
    return area;
}
}

void ModernFolderStatusDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    const auto model = qobject_cast<const FolderStatusModel *>(index.model());
    if (!model) {
        FolderStatusDelegate::paint(painter, option, index);
        return;
    }

    const auto palette = currentPalette();
    switch (model->classify(index)) {
    case FolderStatusModel::AddButton: {
        const auto buttonRect = addButtonRect(fullWidthRow(option), option.direction);
        FolderRowPainter::paintAddButton(painter, option, buttonRect, tr("Add Folder Sync Connection"), _pressedAddButton == index, palette);
        return;
    }
    case FolderStatusModel::RootFolder: {
        auto row = FolderRowPainter::RootFolderRow{};
        row.statusIcon = qvariant_cast<QIcon>(index.data(FolderStatusIconRole));
        row.alias = index.data(HeaderRole).toString();
        row.syncText = index.data(FolderSyncText).toString();
        row.localPath = index.data(FolderPathRole).toString();
        row.conflicts = index.data(FolderConflictMsg).toStringList();
        row.errors = index.data(FolderErrorMsg).toStringList();
        row.infos = index.data(FolderInfoMsg).toStringList();
        row.overallPercent = index.data(SyncProgressOverallPercent).toInt();
        row.overallProgress = index.data(SyncProgressOverallString).toString();
        row.itemProgress = index.data(SyncProgressItemString).toString();
        row.connected = index.data(FolderAccountConnected).toBool();
        row.needsSandboxAccess = index.data(FolderNeedsSandboxBookmark).toBool();
        row.sandboxButtonText = FolderStatusDelegate::tr("Grant access");

        const auto optionsRect = optionsButtonRect(option.rect, option.direction);
        const auto optionsHovered = (option.state & QStyle::State_MouseOver) && optionsRect.contains(_mousePosition);
        FolderRowPainter::paintRootFolder(painter, option, row, optionsRect, optionsHovered, palette);
        return;
    }
    case FolderStatusModel::SubFolder:
    case FolderStatusModel::FetchLabel:
        FolderStatusDelegate::paint(painter, option, index);
        return;
    }
}

bool ModernFolderStatusDelegate::editorEvent(QEvent *event, QAbstractItemModel *model, const QStyleOptionViewItem &option, const QModelIndex &index)
{
    switch (event->type()) {
    case QEvent::MouseButtonPress:
    case QEvent::MouseMove: {
        const auto mouseEvent = dynamic_cast<QMouseEvent *>(event);
        if (!mouseEvent) {
            break;
        }
        _mousePosition = mouseEvent->position().toPoint();
        const auto pressed = mouseEvent->buttons() != Qt::NoButton ? QPersistentModelIndex(index) : QPersistentModelIndex();
        if (_pressedAddButton != pressed || event->type() == QEvent::MouseMove) {
            _pressedAddButton = pressed;
            if (const auto view = qobject_cast<const QAbstractItemView *>(option.widget)) {
                view->viewport()->update();
            }
        }
        break;
    }
    case QEvent::MouseButtonRelease:
        _pressedAddButton = QPersistentModelIndex();
        break;
    default:
        break;
    }
    return FolderStatusDelegate::editorEvent(event, model, option, index);
}

void ModernFolderStatusDelegate::initStyleOption(QStyleOptionViewItem *option, const QModelIndex &index) const
{
    FolderStatusDelegate::initStyleOption(option, index);

    const auto model = qobject_cast<const FolderStatusModel *>(index.model());
    if (!model || model->classify(index) != FolderStatusModel::SubFolder) {
        return;
    }

    // Plain folders get the Fluent folder icon; encrypted and broken ones keep their lock icons.
    const auto info = model->infoForIndex(index);
    if (!info || info->isEncrypted() || info->_isNonDecryptable || (info->_size > 0 && model->isAnyAncestorEncrypted(index))) {
        return;
    }
    option->icon = SettingsStyle::icon(u"file-folder"_s, QColor(u"#0ea5e9"_s), subfolderIconSize, subfolderIconSize);
    option->decorationSize = QSize(subfolderIconSize, subfolderIconSize);
}

}
