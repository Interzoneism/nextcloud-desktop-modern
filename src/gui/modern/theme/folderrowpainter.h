/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#pragma once

#include "modern/theme/settingsstyle.h"

#include <QIcon>
#include <QString>
#include <QStringList>
#include <QStyleOptionViewItem>

class QPainter;

namespace OCC::Modern::FolderRowPainter
{

/// What a sync folder row of the account page shows, read from FolderStatusModel.
struct RootFolderRow {
    QIcon statusIcon;
    QString alias;
    QString syncText;
    QString localPath;
    QStringList conflicts;
    QStringList errors;
    QStringList infos;
    int overallPercent = 0;
    QString overallProgress;
    QString itemProgress;
    bool connected = true;
    bool needsSandboxAccess = false;
    QString sandboxButtonText;
};

/// Height of a sync folder row without message boxes; the same formula as FolderStatusDelegate.
[[nodiscard]] int rootFolderHeightWithoutMessages(const QFont &font);

/**
 * Paints a sync folder row in the modern style.
 *
 * Uses the geometry of FolderStatusDelegate: the height its sizeHint() reserves and the options
 * button at @p optionsButtonRect, so clicks keep landing where AccountSettings expects them.
 */
void paintRootFolder(QPainter *painter,
                     const QStyleOptionViewItem &option,
                     const RootFolderRow &row,
                     const QRect &optionsButtonRect,
                     bool optionsButtonHovered,
                     const SettingsStyle::Palette &palette);

/// Paints the "Add Folder Sync Connection" row as an outlined accent button at @p buttonRect.
void paintAddButton(QPainter *painter,
                    const QStyleOptionViewItem &option,
                    const QRect &buttonRect,
                    const QString &text,
                    bool pressed,
                    const SettingsStyle::Palette &palette);

}
