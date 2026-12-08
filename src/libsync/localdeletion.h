/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#pragma once

#include "owncloudlib.h"

#include "common/syncjournalfilerecord.h"

#include <QString>
#include <QStringList>

#include <functional>
#include <optional>

namespace OCC::LocalDeletion
{

/**
 * @brief How an item left the sync folder.
 */
enum class Method {
    RecycleBin, ///< Moved to the Recycle Bin (Windows) or the desktop trash.
    Backup, ///< Moved to the client's own backup folder, see backupDirectory().
    Removed, ///< Removed outright, because it held no local data (an online-only placeholder or an empty folder).
    Failed, ///< Still in place.
};

struct Result {
    Method method = Method::Failed;
    /** Where the item can be found again, when it was moved. */
    QString location;
    QString error;

    [[nodiscard]] bool succeeded() const
    {
        return method != Method::Failed;
    }
};

/** @brief Use the Recycle Bin before the backup folder. On by default; tests turn it off. */
OWNCLOUDSYNC_EXPORT void setRecycleBinEnabled(bool enabled);
[[nodiscard]] OWNCLOUDSYNC_EXPORT bool recycleBinEnabled();

/** @brief Folder that keeps items the Recycle Bin refused, in `<date>/<sync folder name>/<path>`. */
OWNCLOUDSYNC_EXPORT void setBackupDirectory(const QString &path);
[[nodiscard]] OWNCLOUDSYNC_EXPORT QString backupDirectory();

/**
 * @brief Moves a file or folder out of the sync folder so that it can be restored.
 *
 * Tries the Recycle Bin first and the backup folder second. On Windows, an item the Recycle
 * Bin would destroy instead of keeping, for example because it is too large, goes to the
 * backup folder. Nothing is ever deleted permanently: if both fail, the item stays in place.
 *
 * @param absolutePath the item to move
 * @param syncFolderName the sync folder's name, used to group the backup folder
 * @param relativePath the item's path inside the sync folder, used for its place in the backup folder
 */
[[nodiscard]] OWNCLOUDSYNC_EXPORT Result preserve(const QString &absolutePath, const QString &syncFolderName, const QString &relativePath);

/** @brief Removes an item that holds no local data, such as an online-only placeholder. */
[[nodiscard]] OWNCLOUDSYNC_EXPORT Result removeWithoutData(const QString &absolutePath);

/**
 * @brief Whether the local item is still the one that the journal record describes.
 *
 * A file matches when its size and modification time are those of the last sync and, when
 * both are known, its inode too. A file that was replaced by another one with the same name,
 * size and time therefore does not match.
 */
[[nodiscard]] OWNCLOUDSYNC_EXPORT bool matchesRecord(const QString &absolutePath, const SyncJournalFileRecord &record);

/** @brief Sorted result of planDirectoryRemoval(). All paths are relative to the sync folder. */
struct Plan {
    /** Items that hold data this client never synced, or that changed since the last sync. */
    QStringList keep;
    /** Folders that must stay because something inside them is kept, deepest last. */
    QStringList keptFolders;
    /** Outermost items that can go, files and whole folders. Empty when nothing can be removed. */
    QStringList removable;

    [[nodiscard]] bool removesEverything() const
    {
        return keep.isEmpty();
    }
};

using RecordLookup = std::function<std::optional<SyncJournalFileRecord>(const QString &relativePath)>;
/** Whether an item may go whatever the journal says, e.g. Thumbs.db or an online-only placeholder. */
using DisposableCheck = std::function<bool(const QString &relativePath, bool isDirectory)>;

/**
 * @brief Decides what may go when the server removed the folder @p relativeFolder.
 *
 * Every entry below the folder is checked against the journal: entries that were synced and
 * did not change since are removable; entries that are unknown to the journal (and not
 * disposable) or that changed are kept, and so are the folders that contain them.
 */
[[nodiscard]] OWNCLOUDSYNC_EXPORT Plan planFolderRemoval(const QString &syncRoot,
                                                         const QString &relativeFolder,
                                                         const RecordLookup &lookup,
                                                         const DisposableCheck &isDisposable);

}
