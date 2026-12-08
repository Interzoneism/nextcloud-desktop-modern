/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#pragma once

#include "owncloudlib.h"

#include <QJsonObject>
#include <QString>

namespace OCC
{

/**
 * @brief Append-only record of every action of a sync run that removes or replaces data.
 *
 * Each action is one JSON line in `sync-actions.jsonl`, with the time, the sync folder, the
 * path, what was done and where the data went. Unlike the debug log, nothing is filtered or
 * collapsed. A file that grows past the size limit is renamed with a number and a new one is
 * started; the oldest files are removed once there are more than the limit allows.
 */
class OWNCLOUDSYNC_EXPORT SyncActionLog
{
public:
    /** @brief Where the log files are written. Defaults to `<AppLocalDataLocation>/sync-actions`. */
    static void setDirectory(const QString &path);
    [[nodiscard]] static QString directory();
    [[nodiscard]] static QString currentFilePath();

    /**
     * @brief Writes one action.
     *
     * @param action what happened, such as `local-delete` or `remote-delete`
     * @param syncFolder the local sync folder
     * @param path the item, relative to the sync folder
     * @param details further fields, such as `method`, `location`, `reason` or `error`
     */
    static void record(const QString &action, const QString &syncFolder, const QString &path, const QJsonObject &details = {});
};

}
