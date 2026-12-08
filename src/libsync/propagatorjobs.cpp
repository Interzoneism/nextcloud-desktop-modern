/*
 * SPDX-FileCopyrightText: 2020 Nextcloud GmbH and Nextcloud contributors
 * SPDX-FileCopyrightText: 2014 ownCloud GmbH
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "account.h"
#include "propagatedownloadencrypted.h"
#include "propagatorjobs.h"
#include "owncloudpropagator.h"
#include "owncloudpropagator_p.h"
#include "propagateremotemove.h"
#include "common/utility.h"
#include "common/syncjournaldb.h"
#include "common/syncjournalfilerecord.h"
#include "filesystem.h"
#include "syncactionlog.h"
#include <qfile.h>
#include <qdir.h>
#include <qdiriterator.h>
#include <qtemporaryfile.h>
#include <qsavefile.h>
#include <QDateTime>
#include <qstack.h>
#include <QCoreApplication>
#include <QJsonObject>

#include <filesystem>
#include <ctime>
#include <optional>

using namespace Qt::StringLiterals;


namespace OCC {

Q_LOGGING_CATEGORY(lcPropagateLocalRemove, "nextcloud.sync.propagator.localremove", QtInfoMsg)
Q_LOGGING_CATEGORY(lcPropagateLocalMkdir, "nextcloud.sync.propagator.localmkdir", QtInfoMsg)
Q_LOGGING_CATEGORY(lcPropagateLocalRename, "nextcloud.sync.propagator.localrename", QtInfoMsg)


QByteArray localFileIdFromFullId(const QByteArray &id)
{
    return id.left(8);
}

QString PropagateLocalRemove::syncFolderName() const
{
    return QDir(propagator()->localPath()).dirName();
}

void PropagateLocalRemove::logAction(const QString &path, const LocalDeletion::Result &result, const QString &outcome) const
{
    auto details = QJsonObject{
        {u"reason"_s, _item->_discoveryResult},
        {u"outcome"_s, outcome},
    };
    switch (result.method) {
    case LocalDeletion::Method::RecycleBin:
        details.insert(u"method"_s, u"recycle-bin"_s);
        break;
    case LocalDeletion::Method::Backup:
        details.insert(u"method"_s, u"backup"_s);
        break;
    case LocalDeletion::Method::Removed:
        details.insert(u"method"_s, u"removed-no-local-data"_s);
        break;
    case LocalDeletion::Method::Failed:
        break;
    }
    if (!result.location.isEmpty()) {
        details.insert(u"location"_s, QDir::toNativeSeparators(result.location));
    }
    if (!result.error.isEmpty()) {
        details.insert(u"error"_s, result.error);
    }
    SyncActionLog::record(u"local-delete"_s, propagator()->localPath(), path, details);
}

LocalDeletion::Result PropagateLocalRemove::removeItem(const QString &relativePath)
{
    const auto absolutePath = propagator()->fullLocalPath(relativePath);
    Q_EMIT propagator()->touchedFile(absolutePath);
    const auto &vfs = propagator()->syncOptions()._vfs;
    if (vfs && !FileSystem::isDir(absolutePath) && vfs->isDehydratedPlaceholder(absolutePath)) {
        return LocalDeletion::removeWithoutData(absolutePath);
    }
    return LocalDeletion::preserve(absolutePath, syncFolderName(), relativePath);
}

bool PropagateLocalRemove::isDisposable(const QString &relativePath, const bool isDirectory) const
{
    const auto &vfs = propagator()->syncOptions()._vfs;
    if (!isDirectory && vfs && vfs->isDehydratedPlaceholder(propagator()->fullLocalPath(relativePath))) {
        return true;
    }
    return propagator()->isDisposableLocalItem(relativePath, isDirectory);
}

void PropagateLocalRemove::removeFile(const QString &filename)
{
    const auto &vfs = propagator()->syncOptions()._vfs;
    if (vfs && vfs->isDehydratedPlaceholder(filename)) {
        const auto result = LocalDeletion::removeWithoutData(filename);
        logAction(_item->_file, result, result.succeeded() ? u"removed"_s : u"kept-error"_s);
        if (!result.succeeded()) {
            //: %1 is the file's path in the sync folder, %2 the reason, e.g. "Access is denied"
            done(SyncFileItem::NormalError, tr("Could not remove the online-only file %1: %2").arg(_item->_file, result.error), ErrorCategory::GenericError);
            return;
        }
        finishRemoval();
        return;
    }

    SyncJournalFileRecord record;
    if (!propagator()->_journal->getFileRecord(_item->_originalFile, &record)) {
        //: %1 is the file's path in the sync folder
        done(SyncFileItem::NormalError, tr("Could not read the sync journal for %1").arg(_item->_originalFile), ErrorCategory::GenericError);
        return;
    }
    // A placeholder that was never downloaded has no synced content to compare with; it still goes to the Recycle Bin.
    if (record.isValid() && !record.isVirtualFile() && !LocalDeletion::matchesRecord(filename, record)) {
        // Keeping the record lets the next sync see a local change and upload the file again.
        qCWarning(lcPropagateLocalRemove) << "Not removing" << _item->_file << "- it changed on this computer after the last sync";
        logAction(_item->_file, {}, u"kept-changed-locally"_s);
        propagator()->_anotherSyncNeeded = true;
        done(SyncFileItem::Restoration,
             tr("Kept because it changed on this computer after it was deleted on the server. It will be uploaded again."),
             ErrorCategory::NoError);
        return;
    }

    const auto result = removeItem(_item->_file);
    logAction(_item->_file, result, result.succeeded() ? u"removed"_s : u"kept-error"_s);
    if (!result.succeeded()) {
        done(SyncFileItem::NormalError,
             //: %1 is the reason, e.g. "Access is denied"
             tr("Could not move the file to the Recycle Bin, so it was kept: %1").arg(result.error),
             ErrorCategory::GenericError);
        return;
    }
    finishRemoval();
}

void PropagateLocalRemove::removeFolder()
{
    const auto plan = LocalDeletion::planFolderRemoval(
        propagator()->localPath(),
        _item->_file,
        [this](const QString &relativePath) -> std::optional<SyncJournalFileRecord> {
            SyncJournalFileRecord record;
            if (!propagator()->_journal->getFileRecord(relativePath, &record)) {
                return std::nullopt;
            }
            return record;
        },
        [this](const QString &relativePath, const bool isDirectory) {
            return isDisposable(relativePath, isDirectory);
        });

    auto failures = QStringList{};
    for (const auto &relativePath : plan.removable) {
        removeTree(relativePath, &failures);
    }

    if (!failures.isEmpty()) {
        done(SyncFileItem::NormalError,
             //: %1 is a list of items with the reason each one could not be moved
             tr("Some items could not be moved to the Recycle Bin and were kept: %1").arg(failures.join(u"; "_s)),
             ErrorCategory::GenericError);
        return;
    }

    if (plan.removesEverything()) {
        finishRemoval();
        return;
    }

    for (const auto &kept : plan.keep) {
        logAction(kept, {}, u"kept-not-synced"_s);
    }
    // Forgetting the folders makes the next sync see them as new local folders and upload them with their contents.
    for (const auto &folder : plan.keptFolders) {
        if (!propagator()->_journal->deleteFileRecord(folder, false)) {
            qCWarning(lcPropagateLocalRemove) << "Could not delete the journal record of" << folder;
        }
    }
    propagator()->_journal->commit(u"Local remove, kept unsynced items"_s);
    propagator()->_anotherSyncNeeded = true;
    qCWarning(lcPropagateLocalRemove) << "Kept" << _item->_file << "because it holds items that were never uploaded or that changed:" << plan.keep;
    done(SyncFileItem::Restoration,
         //: %n is the number of files kept
         tr("Kept because it contains %n file(s) that were not uploaded yet. The folder will be uploaded again.", "", plan.keep.size()),
         ErrorCategory::NoError);
}

void PropagateLocalRemove::removeTree(const QString &relativePath, QStringList *failures)
{
    const auto result = removeItem(relativePath);
    const auto absolutePath = propagator()->fullLocalPath(relativePath);
    if (!result.succeeded() && FileSystem::isDir(absolutePath) && !FileSystem::isSymLink(absolutePath)) {
        // For example a locked file inside: move what can be moved, keep the rest.
        qCInfo(lcPropagateLocalRemove) << "Could not move" << relativePath << "in one piece, moving its items one by one:" << result.error;
        const auto entries = QDir(absolutePath).entryList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
        const auto failuresBefore = failures->size();
        for (const auto &entry : entries) {
            removeTree(relativePath + u'/' + entry, failures);
        }
        // Only an empty folder is left when every item was moved; removing it loses no data.
        if (failures->size() == failuresBefore && QDir().rmdir(absolutePath)) {
            logAction(relativePath, {LocalDeletion::Method::Removed, {}, {}}, u"removed"_s);
            if (relativePath != _item->_file && !propagator()->_journal->deleteFileRecord(relativePath, true)) {
                qCWarning(lcPropagateLocalRemove) << "Could not delete the journal record of" << relativePath;
            }
        }
        return;
    }

    logAction(relativePath, result, result.succeeded() ? u"removed"_s : u"kept-error"_s);
    if (!result.succeeded()) {
        failures->append(u"%1: %2"_s.arg(relativePath, result.error));
        return;
    }
    if (relativePath != _item->_file && !propagator()->_journal->deleteFileRecord(relativePath, true)) {
        qCWarning(lcPropagateLocalRemove) << "Could not delete the journal record of" << relativePath;
    }
}

void PropagateLocalRemove::finishRemoval()
{
    propagator()->reportProgress(*_item, 0);
    if (!propagator()->_journal->deleteFileRecord(_item->_originalFile, _item->isDirectory())) {
        qCWarning(lcPropagateLocalRemove()) << "could not delete file from local DB" << _item->_originalFile;
        done(SyncFileItem::NormalError, tr("Could not delete file record %1 from local DB").arg(_item->_originalFile), ErrorCategory::GenericError);
        return;
    }
    propagator()->_journal->commit("Local remove");
    done(SyncFileItem::Success, {}, ErrorCategory::NoError);
}

void PropagateLocalRemove::start()
{
    qCInfo(lcPropagateLocalRemove) << "Start propagate local remove job";
    qCInfo(lcPermanentLog) << "delete" << _item->_file << _item->_discoveryResult;

    if (propagator()->_abortRequested) {
        return;
    }

    const QString filename = propagator()->fullLocalPath(_item->_file);
    qCInfo(lcPropagateLocalRemove) << "Going to delete:" << filename;

    if (propagator()->localPathContainsSymlink(_item->_file)) {
        qCWarning(lcPropagateLocalRemove) << "Do not delete through a symlink, dropping the stale record" << _item->_file;
        if (!propagator()->_journal->deleteFileRecord(_item->_originalFile, _item->isDirectory())) {
            qCWarning(lcPropagateLocalRemove) << "could not delete file record from local DB" << _item->_originalFile;
        }
        propagator()->_journal->commit("Local remove symlink");
        done(SyncFileItem::FileIgnored, OwncloudPropagator::symlinkNotSupportedMessage(), ErrorCategory::NoError);
        return;
    }

    if (propagator()->localFileNameClash(_item->_file)) {
        done(SyncFileItem::FileNameClash, tr("Could not remove %1 because of a local file name clash").arg(QDir::toNativeSeparators(filename)), ErrorCategory::GenericError);
        return;
    }

    if (!FileSystem::fileExists(filename)) {
        finishRemoval();
    } else if (FileSystem::isDir(filename) && !FileSystem::isSymLink(filename)) {
        removeFolder();
    } else {
        removeFile(filename);
    }
}

void PropagateLocalMkdir::start()
{
    if (propagator()->_abortRequested) {
        return;
    }

    startLocalMkdir();
}

void PropagateLocalMkdir::setDeleteExistingFile(bool enabled)
{
    _deleteExistingFile = enabled;
}

void PropagateLocalMkdir::startLocalMkdir()
{
    if (propagator()->localPathContainsSymlink(_item->_file)) {
        qCWarning(lcPropagateLocalMkdir) << "Do not create a folder through a symlink" << _item->_file;
        done(SyncFileItem::FileIgnored, OwncloudPropagator::symlinkNotSupportedMessage(), ErrorCategory::NoError);
        return;
    }

    QDir newDir(propagator()->fullLocalPath(_item->_file));
    QString newDirStr = QDir::toNativeSeparators(newDir.path());

    // When turning something that used to be a file into a directory
    // we need to delete the file first.
    if (FileSystem::fileExists(newDirStr) && FileSystem::isFile(newDirStr)) {
        if (_deleteExistingFile) {
            const auto result = LocalDeletion::preserve(newDirStr, QDir(propagator()->localPath()).dirName(), _item->_file);
            SyncActionLog::record(u"local-replace-file-with-folder"_s,
                                  propagator()->localPath(),
                                  _item->_file,
                                  {{u"location"_s, QDir::toNativeSeparators(result.location)}, {u"error"_s, result.error}});
            if (!result.succeeded()) {
                done(SyncFileItem::NormalError,
                    tr("could not delete file %1, error: %2")
                        .arg(newDirStr, result.error), ErrorCategory::GenericError);
                return;
            }
        } else if (_item->_instruction == CSYNC_INSTRUCTION_CONFLICT) {
            QString error;
            if (!propagator()->createConflict(_item, _associatedComposite, &error)) {
                done(SyncFileItem::SoftError, error, ErrorCategory::GenericError);
                return;
            }
        }
    }

    if (Utility::fsCasePreserving() && propagator()->localFileNameClash(_item->_file)) {
        qCWarning(lcPropagateLocalMkdir) << "New folder to create locally already exists with different case:" << _item->_file;
        done(SyncFileItem::FileNameClash, tr("Folder %1 cannot be created because of a local file or folder name clash!").arg(newDirStr), ErrorCategory::GenericError);
        return;
    }

    auto parentFolderPath = std::filesystem::path{};
    auto parentNeedRollbackPermissions = false;
    try {
        const auto newDirPath = std::filesystem::path{newDirStr.toStdWString()};
        Q_ASSERT(newDirPath.has_parent_path());
        parentFolderPath = newDirPath.parent_path();
        if (FileSystem::isFolderReadOnly(parentFolderPath)) {
            FileSystem::setFolderPermissions(QString::fromStdWString(parentFolderPath.wstring()), FileSystem::FolderPermissions::ReadWrite);
            parentNeedRollbackPermissions = true;
            Q_EMIT propagator()->touchedFile(QString::fromStdWString(parentFolderPath.wstring()));
        }
    }
    catch (const std::filesystem::filesystem_error &e)
    {
        qCWarning(lcPropagateLocalMkdir) << "exception when checking parent folder access rights" << e.what() << e.path1().c_str() << e.path2().c_str();
    }
    catch (const std::system_error &e)
    {
        qCWarning(lcPropagateLocalMkdir) << "exception when checking parent folder access rights" << e.what();
    }
    catch (...)
    {
        qCWarning(lcPropagateLocalMkdir) << "exception when checking parent folder access rights";
    }

    Q_EMIT propagator()->touchedFile(newDirStr);
    QDir localDir(propagator()->localPath());
    if (!localDir.mkpath(_item->_file)) {
        done(SyncFileItem::NormalError, tr("Could not create folder %1").arg(newDirStr), ErrorCategory::GenericError);
        return;
    }

    if (!_item->_remotePerm.isNull() &&
        !_item->_remotePerm.hasPermissionsForReadWrite()) {
        try {
            FileSystem::setFolderPermissions(newDirStr, FileSystem::FolderPermissions::ReadOnly);
        }
        catch (const std::filesystem::filesystem_error &e)
        {
            qCWarning(lcPropagateLocalMkdir) << "exception when checking parent folder access rights" << e.what() << e.path1().c_str() << e.path2().c_str();
            done(SyncFileItem::NormalError, tr("The folder %1 cannot be made read-only: %2").arg(_item->_file, e.what()), ErrorCategory::GenericError);
            return;
        }
        catch (const std::system_error &e)
        {
            qCWarning(lcPropagateLocalMkdir) << "exception when checking parent folder access rights" << e.what();
            done(SyncFileItem::NormalError, tr("The folder %1 cannot be made read-only: %2").arg(_item->_file, e.what()), ErrorCategory::GenericError);
            return;
        }
        catch (...)
        {
            qCWarning(lcPropagateLocalMkdir) << "exception when checking parent folder access rights";
            done(SyncFileItem::NormalError, tr("The folder %1 cannot be made read-only: %2").arg(_item->_file, tr("unknown exception")), ErrorCategory::GenericError);
            return;
        }
    }

    try {
        if (parentNeedRollbackPermissions) {
            FileSystem::setFolderPermissions(QString::fromStdWString(parentFolderPath.wstring()), FileSystem::FolderPermissions::ReadOnly);
            Q_EMIT propagator()->touchedFile(QString::fromStdWString(parentFolderPath.wstring()));
        }
    }
    catch (const std::filesystem::filesystem_error &e)
    {
        qCWarning(lcPropagateLocalMkdir) << "exception when checking parent folder access rights" << e.what() << e.path1().c_str() << e.path2().c_str();
    }
    catch (const std::system_error &e)
    {
        qCWarning(lcPropagateLocalMkdir) << "exception when checking parent folder access rights" << e.what();
    }
    catch (...)
    {
        qCWarning(lcPropagateLocalMkdir) << "exception when checking parent folder access rights";
    }

    // Insert the directory into the database. The correct etag will be set later,
    // once all contents have been propagated, because should_update_metadata is true.
    // Adding an entry with a dummy etag to the database still makes sense here
    // so the database is aware that this folder exists even if the sync is aborted
    // before the correct etag is stored.
    SyncFileItem newItem(*_item);
    newItem._etag = "_invalid_";
    const auto result = propagator()->updateMetadata(newItem);
    if (!result) {
        done(SyncFileItem::FatalError, tr("Error updating metadata: %1").arg(result.error()), ErrorCategory::GenericError);
        return;
    } else if (*result == Vfs::ConvertToPlaceholderResult::Locked) {
        done(SyncFileItem::SoftError, tr("The file %1 is currently in use").arg(newItem._file), ErrorCategory::GenericError);
        return;
    }
    propagator()->_journal->commit("localMkdir");

    auto resultStatus = _item->_instruction == CSYNC_INSTRUCTION_CONFLICT
        ? SyncFileItem::Conflict
        : SyncFileItem::Success;
    done(resultStatus, {}, ErrorCategory::NoError);
}

PropagateLocalRename::PropagateLocalRename(OwncloudPropagator *propagator, const SyncFileItemPtr &item)
    : PropagateItemJob(propagator, item)
{
    qCDebug(lcPropagateLocalRename) << _item->_file << _item->_renameTarget << _item->_originalFile;
}

void PropagateLocalRename::start()
{
    if (propagator()->_abortRequested) {
        return;
    }

    auto &vfs = propagator()->syncOptions()._vfs;
    const auto previousNameInDb = propagator()->adjustRenamedPath(_item->_file);

    for (const auto &path : {previousNameInDb, _item->_renameTarget}) {
        if (!propagator()->localPathContainsSymlink(path)) {
            continue;
        }
        qCWarning(lcPropagateLocalRename) << "Do not rename through a symlink" << path;
        done(SyncFileItem::FileIgnored, OwncloudPropagator::symlinkNotSupportedMessage(), ErrorCategory::NoError);
        return;
    }

    const auto existingFile = propagator()->fullLocalPath(previousNameInDb);
    const auto targetFile = propagator()->fullLocalPath(_item->_renameTarget);
    const auto originalFile = propagator()->fullLocalPath(_item->_originalFile);

    const auto origExists = FileSystem::fileExists(originalFile);
    const auto existingExists = FileSystem::fileExists(existingFile);
    const auto targetExists = FileSystem::fileExists(targetFile);
    const auto fileAlreadyMoved = (!origExists || !existingExists) && targetExists;
    auto pinState = OCC::PinState::Unspecified;
    if (!fileAlreadyMoved) {
        auto pinStateResult = vfs->pinState(propagator()->adjustRenamedPath(_item->_file));
        if (pinStateResult) {
            pinState = pinStateResult.get();
        }
    }

    // if the file is a file underneath a moved dir, the _item->file is equal
    // to _item->renameTarget and the file is not moved as a result.
    qCDebug(lcPropagateLocalRename) << _item->_file << _item->_renameTarget << _item->_originalFile << previousNameInDb << (fileAlreadyMoved ? "original file has already moved" : "original file is still there");
    qCDebug(lcPropagateLocalRename()) << (origExists ? "original file exists" : "original file is missing") << originalFile << _item->_originalFile;
    qCDebug(lcPropagateLocalRename()) << (existingExists ? "existing file exists" : "existing file is missing") << existingFile << previousNameInDb;
    Q_ASSERT(origExists || existingExists);
    if (_item->_file != _item->_renameTarget) {
        propagator()->reportProgress(*_item, 0);
        qCDebug(lcPropagateLocalRename) << "MOVE " << existingFile << " => " << targetFile;

        if (QString::compare(_item->_file, _item->_renameTarget, Qt::CaseInsensitive) != 0
            && propagator()->localFileNameClash(_item->_renameTarget)) {

            qCInfo(lcPropagateLocalRename) << "renaming a case clashed item" << _item->_file << _item->_renameTarget;
            if (_item->isDirectory()) {
                // #HotFix
                // fix a crash (we can not create a conflicted copy for folders)
                // right now, the conflict resolution will not even work for this scenario with folders,
                // but, let's fix it step by step, this will be a second stage
                done(SyncFileItem::FileNameClash,
                     tr("Folder %1 cannot be renamed because of a local file or folder name clash!").arg(_item->_file),
                     ErrorCategory::GenericError);
                return;
            }
            const auto caseClashConflictResult = propagator()->createCaseClashConflict(_item, existingFile);
            if (caseClashConflictResult) {
                done(SyncFileItem::SoftError, *caseClashConflictResult, ErrorCategory::GenericError);
            } else {
                done(SyncFileItem::FileNameClash, tr("File %1 downloaded but it resulted in a local file name clash!").arg(QDir::toNativeSeparators(_item->_file)), ErrorCategory::GenericError);
            }
            return;
        }

        auto targetParentFolderPath = std::filesystem::path{};
        auto targetParentFolderWasReadOnly = false;
        try {
            const auto newDirPath = std::filesystem::path{targetFile.toStdWString()};
            Q_ASSERT(newDirPath.has_parent_path());
            targetParentFolderPath = newDirPath.parent_path();
            if (FileSystem::isFolderReadOnly(targetParentFolderPath)) {
                targetParentFolderWasReadOnly = true;
                FileSystem::setFolderPermissions(QString::fromStdWString(targetParentFolderPath.wstring()), FileSystem::FolderPermissions::ReadWrite);
                Q_EMIT propagator()->touchedFile(QString::fromStdWString(targetParentFolderPath.wstring()));
            }
        }
        catch (const std::filesystem::filesystem_error &e)
        {
            qCWarning(lcPropagateLocalRename) << "exception when checking parent folder access rights" << e.what() << e.path1().c_str() << e.path2().c_str();
        }
        catch (const std::system_error &e)
        {
            qCWarning(lcPropagateLocalRename) << "exception when checking parent folder access rights" << e.what();
        }
        catch (...)
        {
            qCWarning(lcPropagateLocalRename) << "exception when checking parent folder access rights";
        }

        auto originParentFolderPath = std::filesystem::path{};
        auto originParentFolderWasReadOnly = false;
        try {
            const auto newDirPath = std::filesystem::path{existingFile.toStdWString()};
            Q_ASSERT(newDirPath.has_parent_path());
            originParentFolderPath = newDirPath.parent_path();
            if (FileSystem::isFolderReadOnly(originParentFolderPath)) {
                originParentFolderWasReadOnly = true;
                FileSystem::setFolderPermissions(QString::fromStdWString(originParentFolderPath.wstring()), FileSystem::FolderPermissions::ReadWrite);
                Q_EMIT propagator()->touchedFile(QString::fromStdWString(originParentFolderPath.wstring()));
            }
        }
        catch (const std::filesystem::filesystem_error &e)
        {
            qCWarning(lcPropagateLocalRename) << "exception when checking parent folder access rights" << e.what() << e.path1().c_str() << e.path2().c_str();
        }
        catch (const std::system_error &e)
        {
            qCWarning(lcPropagateLocalRename) << "exception when checking parent folder access rights" << e.what();
        }
        catch (...)
        {
            qCWarning(lcPropagateLocalRename) << "exception when checking parent folder access rights";
        }

        const auto restoreTargetPermissions = [this] (const auto &parentFolderPath) {
            try {
                FileSystem::setFolderPermissions(QString::fromStdWString(parentFolderPath.wstring()), FileSystem::FolderPermissions::ReadOnly);
                Q_EMIT propagator()->touchedFile(QString::fromStdWString(parentFolderPath.wstring()));
            }
            catch (const std::filesystem::filesystem_error &e)
            {
                qCWarning(lcPropagateLocalRename) << "exception when checking parent folder access rights" << e.what() << e.path1().c_str() << e.path2().c_str();
            }
            catch (const std::system_error &e)
            {
                qCWarning(lcPropagateLocalRename) << "exception when checking parent folder access rights" << e.what();
            }
            catch (...)
            {
                qCWarning(lcPropagateLocalRename) << "exception when checking parent folder access rights";
            }
        };

        const auto folderPermissionsHandler = FileSystem::FilePermissionsRestore{existingFile, FileSystem::FolderPermissions::ReadWrite};

        Q_EMIT propagator()->touchedFile(existingFile);
        Q_EMIT propagator()->touchedFile(targetFile);
        if (QString renameError; !FileSystem::rename(existingFile, targetFile, &renameError)) {
            if (targetParentFolderWasReadOnly) {
                restoreTargetPermissions(targetParentFolderPath);
            }
            if (originParentFolderWasReadOnly) {
                restoreTargetPermissions(originParentFolderPath);
            }
            done(SyncFileItem::NormalError, renameError, ErrorCategory::GenericError);
            return;
        }

        if (targetParentFolderWasReadOnly) {
            restoreTargetPermissions(targetParentFolderPath);
        }
        if (originParentFolderWasReadOnly) {
            restoreTargetPermissions(originParentFolderPath);
        }
    }

    SyncJournalFileRecord oldRecord;
    if (!propagator()->_journal->getFileRecord(fileAlreadyMoved ? previousNameInDb : _item->_originalFile, &oldRecord)) {
        qCWarning(lcPropagateLocalRename) << "Could not get file from local DB" << _item->_originalFile;
        done(SyncFileItem::NormalError, tr("Could not get file %1 from local DB").arg(_item->_originalFile), ErrorCategory::GenericError);
        return;
    }

    if (fileAlreadyMoved && !deleteOldDbRecord(previousNameInDb)) {
        return;
    } else if (!deleteOldDbRecord(previousNameInDb)) {
        qCWarning(lcPropagateLocalRename) << "Could not delete file from local DB" << _item->_originalFile;
        return;
    }

    if (!vfs->setPinState(_item->_renameTarget, pinState)) {
        qCWarning(lcPropagateLocalRename) << "Could not set pin state of" << _item->_renameTarget << "to old value" << pinState;
        done(SyncFileItem::NormalError, tr("Error setting pin state"), ErrorCategory::GenericError);
        return;
    }

    const auto oldFile = _item->_file;

    if (!_item->isDirectory()) { // Directories are saved at the end
        auto newItem(*_item);
        if (oldRecord.isValid()) {
            newItem._checksumHeader = oldRecord._checksumHeader;
        }
        const auto result = propagator()->updateMetadata(newItem);
        if (!result) {
            done(SyncFileItem::FatalError, tr("Error updating metadata: %1").arg(result.error()), ErrorCategory::GenericError);
            return;
        } else if (*result == Vfs::ConvertToPlaceholderResult::Locked) {
            done(SyncFileItem::SoftError, tr("The file %1 is currently in use").arg(newItem._file), ErrorCategory::GenericError);
            return;
        }
    } else if (!fileAlreadyMoved) {
        qCDebug(lcPropagateLocalRename) << "propagate child items after move from" << existingFile << "to" << targetFile;
        const auto dbQueryResult = propagator()->_journal->getFilesBelowPath(previousNameInDb.toUtf8(), [previousNameInDb, this] (const SyncJournalFileRecord &record) -> void {
            const auto oldFileNameString = propagator()->adjustRenamedPath(QString::fromUtf8(record._path));
            auto newFileNameString = oldFileNameString;
            newFileNameString.replace(0, previousNameInDb.length(), _item->_renameTarget);

            qCDebug(lcPropagateLocalRename) << "child rename from" << oldFileNameString << "to" << newFileNameString;

            if (oldFileNameString == newFileNameString) {
                Q_ASSERT(false);
                return;
            }

            SyncJournalFileRecord oldRecord;
            if (!propagator()->_journal->getFileRecord(oldFileNameString, &oldRecord)) {
                qCWarning(lcPropagateLocalRename) << "Could not get file from local DB" << oldFileNameString;
                return;
            }
            if (!propagator()->_journal->deleteFileRecord(oldFileNameString)) {
                qCWarning(lcPropagateLocalRename) << "could not delete file from local DB" << oldFileNameString;
                return;
            }

            const auto newItem = SyncFileItem::fromSyncJournalFileRecord(oldRecord);
            newItem->_file = newFileNameString;
            newItem->_lockToken.clear();
            newItem->_locked = SyncFileItem::LockStatus::UnlockedItem;
            const auto result = propagator()->updateMetadata(*newItem);
            if (!result) {
                return;
            }
        });
        if (!dbQueryResult) {
            done(SyncFileItem::FatalError, tr("Failed to propagate directory rename in hierarchy"), OCC::ErrorCategory::GenericError);
            return;
        }
        propagator()->_renamedDirectories.insert(oldFile, _item->_renameTarget);
        if (!PropagateRemoteMove::adjustSelectiveSync(propagator()->_journal, oldFile, _item->_renameTarget)) {
            done(SyncFileItem::FatalError, tr("Failed to rename file"), ErrorCategory::GenericError);
            return;
        }
    }
    if (pinState != PinState::Inherited && !vfs->setPinState(_item->_renameTarget, pinState)) {
        done(SyncFileItem::NormalError, tr("Error setting pin state"), ErrorCategory::GenericError);
        return;
    }

    propagator()->_journal->commit("localRename");

    done(SyncFileItem::Success, {}, ErrorCategory::NoError);
}

bool PropagateLocalRename::deleteOldDbRecord(const QString &fileName)
{
    if (SyncJournalFileRecord oldRecord; !propagator()->_journal->getFileRecord(fileName, &oldRecord)) {
        qCWarning(lcPropagateLocalRename) << "Could not get file from local DB" << fileName;
        done(SyncFileItem::NormalError, tr("Could not get file %1 from local DB").arg(fileName), OCC::ErrorCategory::GenericError);
        return false;
    }
    if (!propagator()->_journal->deleteFileRecord(fileName)) {
        qCWarning(lcPropagateLocalRename) << "could not delete file from local DB" << fileName;
        done(SyncFileItem::NormalError, tr("Could not delete file record %1 from local DB").arg(fileName), OCC::ErrorCategory::GenericError);
        return false;
    }

    return true;
}
}

#include "moc_propagatorjobs.cpp"
