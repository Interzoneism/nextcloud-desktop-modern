/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "deletionconfirmation.h"

#include <QMessageBox>

using namespace Qt::StringLiterals;

namespace OCC::Modern
{

void DeletionConfirmation::describe(QMessageBox *messageBox, const SyncFileItem::Direction direction, const QStringList &paths)
{
    //: %n is the number of files and folders that the sync is about to remove
    const auto count = tr("%n item(s) will be removed.", "", static_cast<int>(paths.size()));
    const auto where = direction == SyncFileItem::Down ? tr("Items removed from this computer are moved to the Recycle Bin, so you can get them back.")
                                                       : tr("Items removed from the server are kept in its deleted files, so you can get them back there.");
    messageBox->setInformativeText(count + u' ' + where);
    messageBox->setDetailedText(detailsText(paths));
}

QString DeletionConfirmation::detailsText(const QStringList &paths)
{
    auto lines = paths.mid(0, maxListedItems);
    if (paths.size() > maxListedItems) {
        //: %n is the number of further items that are not listed
        lines.append(tr("… and %n more", "", static_cast<int>(paths.size() - maxListedItems)));
    }
    return lines.join(u'\n');
}

}
