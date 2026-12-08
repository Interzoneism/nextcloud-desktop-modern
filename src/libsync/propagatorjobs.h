/*
 * SPDX-FileCopyrightText: 2020 Nextcloud GmbH and Nextcloud contributors
 * SPDX-FileCopyrightText: 2014 ownCloud GmbH
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#pragma once

#include "localdeletion.h"
#include "owncloudpropagator.h"
#include <QFile>

namespace OCC {

/**
 * Tags for checksum header.
 * It's here for being shared between Upload- and Download Job
 */
constexpr auto checkSumHeaderC = "OC-Checksum";
constexpr auto contentMd5HeaderC = "Content-MD5";
constexpr auto checksumRecalculateOnServerHeaderC = "X-Recalculate-Hash";

/**
 * Whether @p path sits inside the already removed directory @p deletedDir.
 * Compares with a trailing slash so a sibling such as "A/BC" is not mistaken
 * for a child of "A/B".
 */
[[nodiscard]] inline bool isPathInsideDeletedDir(const QString &path, const QString &deletedDir)
{
    return !deletedDir.isEmpty()
        && path.size() > deletedDir.size()
        && path[deletedDir.size()] == QLatin1Char('/')
        && path.startsWith(deletedDir);
}

/**
 * @brief Removes a local item that was removed on the server.
 *
 * Nothing is deleted permanently: items go to the Recycle Bin or the backup folder, see
 * LocalDeletion::preserve(). A file that changed since the last sync is kept, and so is a
 * folder that contains items that were never synced; both are uploaded again by the next sync.
 * @ingroup libsync
 */
class PropagateLocalRemove : public PropagateItemJob
{
    Q_OBJECT
public:
    PropagateLocalRemove(OwncloudPropagator *propagator, const SyncFileItemPtr &item)
        : PropagateItemJob(propagator, item)
    {
    }

    void start() override;

private:
    [[nodiscard]] QString syncFolderName() const;
    [[nodiscard]] bool isDisposable(const QString &relativePath, bool isDirectory) const;
    [[nodiscard]] LocalDeletion::Result removeItem(const QString &relativePath);
    /** Removes an item; a folder that cannot go in one piece is emptied item by item and keeps what cannot be moved. */
    void removeTree(const QString &relativePath, QStringList *failures);
    void logAction(const QString &path, const LocalDeletion::Result &result, const QString &outcome) const;
    void removeFile(const QString &filename);
    void removeFolder();
    void finishRemoval();
};

/**
 * @brief The PropagateLocalMkdir class
 * @ingroup libsync
 */
class PropagateLocalMkdir : public PropagateItemJob
{
    Q_OBJECT
public:
    PropagateLocalMkdir(OwncloudPropagator *propagator, const SyncFileItemPtr &item)
        : PropagateItemJob(propagator, item)
    {
    }
    void start() override;

    /**
     * Whether an existing file with the same name may be deleted before
     * creating the directory.
     *
     * Default: false.
     */
    void setDeleteExistingFile(bool enabled);

private:
    void startLocalMkdir();
    void startDemanglingName(const QString &parentPath);

    bool _deleteExistingFile = false;
};

/**
 * @brief The PropagateLocalRename class
 * @ingroup libsync
 */
class PropagateLocalRename : public PropagateItemJob
{
    Q_OBJECT
public:
    PropagateLocalRename(OwncloudPropagator *propagator, const SyncFileItemPtr &item);
    void start() override;
    [[nodiscard]] JobParallelism parallelism() const override { return _item->isDirectory() ? WaitForFinished : FullParallelism; }

private:
    bool deleteOldDbRecord(const QString &fileName);

};
}
