/*
 * SPDX-FileCopyrightText: 2017 Nextcloud GmbH and Nextcloud contributors
 * SPDX-FileCopyrightText: 2016 ownCloud GmbH
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "config.h"
#include "propagateupload.h"
#include "owncloudpropagator_p.h"
#include "networkjobs.h"
#include "account.h"
#include "common/syncjournaldb.h"
#include "common/syncjournalfilerecord.h"
#include "common/utility.h"
#include "filesystem.h"
#include "propagatorjobs.h"
#include "syncengine.h"
#include "propagateremotemove.h"
#include "deletejob.h"
#include "common/asserts.h"

#include <QNetworkAccessManager>
#include <QFileInfo>
#include <QTimer>
#include <QDateTime>
#include <QDir>
#include <cmath>
#include <cstring>

using namespace Qt::StringLiterals;

namespace OCC {

constexpr auto relativeUploadsPath = "remote.php/dav/uploads/";

QUrl PropagateUploadFileNG::chunkUploadFolderUrl() const
{
    const QString userUploadPath = relativeUploadsPath + propagator()->account()->davUser();
    const QString chunksUploadPath = userUploadPath + QLatin1Char('/') + QString::number(_transferId);
    return Utility::concatUrlPath(propagator()->account()->url(), chunksUploadPath);
}

QUrl PropagateUploadFileNG::chunkUrl(const int chunk) const
{
    Q_ASSERT(chunk >= 1);
    constexpr auto maxChunkDigits = 5; // Chunk V2: max num of chunks is 10000

    // We need to do add leading 0 because the server orders the chunk alphabetically
    const auto chunkNumString = QStringLiteral("%1").arg(chunk, maxChunkDigits, 10, QChar('0'));
    return Utility::concatUrlPath(chunkUploadFolderUrl(), chunkNumString);
}

/*
  State machine:

     *----> doStartUpload()
            Check the db: is there an entry?
              /               \
             no                yes
            /                   \
           /                  PROPFIND
       startNewUpload() <-+        +----------------------------\
          |               |        |                             \
         MKCOL            + slotPropfindFinishedWithError()     slotPropfindFinished()
          |                                                       Is there stale files to remove?
      slotMkColFinished()                                         |                      |
          |                                                       no                    yes
          |                                                       |                      |
          |                                                       |                  DeleteJob
          |                                                       |                      |
    +-----+<------------------------------------------------------+<---  slotDeleteJobFinished()
    |
    +---->  startNextChunk()  ---finished?  --+
                  ^               |          |
                  +---------------+          |
                                             |
    +----------------------------------------+
    |
    +-> MOVE ------> moveJobFinished() ---> finalize()


 */

QByteArray PropagateUploadFileNG::destinationHeader() const
{
    const auto davUrl = Utility::trailingSlashPath(propagator()->account()->davUrl().toString());
    const auto remotePath = QUrl::toPercentEncoding(Utility::noLeadingSlashPath(propagator()->fullRemotePath(_fileToUpload._file)), "/"_ba);
    const auto destination = QString(davUrl + remotePath);
    return destination.toUtf8();
}

void PropagateUploadFileNG::doStartUpload()
{
    propagator()->_activeJobList.append(this);

    const SyncJournalDb::UploadInfo progressInfo = propagator()->_journal->getUploadInfo(_item->_file);
    Q_ASSERT(_item->_modtime > 0);
    if (_item->_modtime <= 0) {
        qCWarning(lcPropagateUpload()) << "invalid modified time" << _item->_file << _item->_modtime;
    }
    if (progressInfo._valid && progressInfo.isChunked() && progressInfo._modtime == _item->_modtime && progressInfo._size == _item->_size) {
        _transferId = progressInfo._transferid;

        const auto job = new LsColJob(propagator()->account(), chunkUploadFolderUrl());
        _jobs.append(job);
        job->setProperties(QList<QByteArray>() << "resourcetype"
                                               << "getcontentlength");
        connect(job, &LsColJob::finishedWithoutError, this, &PropagateUploadFileNG::slotPropfindFinished);
        connect(job, &LsColJob::finishedWithError,
            this, &PropagateUploadFileNG::slotPropfindFinishedWithError);
        connect(job, &QObject::destroyed, this, &PropagateUploadFileCommon::slotJobDestroyed);
        connect(job, &LsColJob::directoryListingIterated,
            this, &PropagateUploadFileNG::slotPropfindIterate);
        job->start();
        return;
    } else if (progressInfo._valid && progressInfo.isChunked()) {
        // The upload info is stale. remove the stale chunks on the server
        _transferId = progressInfo._transferid;
        // Fire and forget. Any error will be ignored.
        (new DeleteJob(propagator()->account(), chunkUploadFolderUrl(), {}, this))->start();
        // startNewUpload will reset the _transferId and the UploadInfo in the db.
    }

    startNewUpload();
}

void PropagateUploadFileNG::slotPropfindIterate(const QString &name, const QMap<QString, QString> &properties)
{
    if (name == chunkUploadFolderUrl().path()) {
        return; // skip the info about the path itself
    }

    bool ok = false;
    QString chunkName = name.mid(name.lastIndexOf('/') + 1);
    auto chunkId = chunkName.toLongLong(&ok);

    if (ok) {
        ServerChunkInfo chunkinfo = { properties["getcontentlength"].toLongLong(), chunkName };
        _serverChunks[chunkId] = chunkinfo;
    }
}

void PropagateUploadFileNG::slotPropfindFinished()
{
    auto job = qobject_cast<LsColJob *>(sender());
    slotJobDestroyed(job); // remove it from the _jobs list
    propagator()->_activeJobList.removeOne(this);

    // Chunked upload v2: numbers range from 1 to 10000
    _currentChunk = 1;
    _sent = 0;
    while (_serverChunks.contains(_currentChunk)) {
        _sent += _serverChunks[_currentChunk].size;
        _serverChunks.remove(_currentChunk);
        ++_currentChunk;
    }

    if (_sent > _fileToUpload._size) {
        // Normally this can't happen because the size is xor'ed with the transfer id, and it is
        // therefore impossible that there is more data on the server than on the file.
        qCCritical(lcPropagateUploadNG) << "Inconsistency while resuming " << _item->_file
                                      << ": the size on the server (" << _sent << ") is bigger than the size of the file ("
                                      << _fileToUpload._size << ")";

        // Wipe the old chunking data.
        // Fire and forget. Any error will be ignored.
        (new DeleteJob(propagator()->account(), chunkUploadFolderUrl(), {}, this))->start();

        propagator()->_activeJobList.append(this);
        startNewUpload();
        return;
    }

    qCInfo(lcPropagateUploadNG) << "Resuming " << _item->_file << " from chunk " << _currentChunk << "; sent =" << _sent;

    if (!_serverChunks.isEmpty()) {
        qCInfo(lcPropagateUploadNG) << "To Delete" << _serverChunks.keys();
        propagator()->_activeJobList.append(this);
        _removeJobError = false;

        // Make sure that if there is a "hole" and then a few more chunks, on the server
        // we should remove the later chunks. Otherwise when we do dynamic chunk sizing, we may end up
        // with corruptions if there are too many chunks, or if we abort and there are still stale chunks.
        for (const auto &serverChunk : std::as_const(_serverChunks)) {
            auto job = new DeleteJob(propagator()->account(), Utility::concatUrlPath(chunkUploadFolderUrl(), serverChunk.originalName), {}, this);
            QObject::connect(job, &DeleteJob::finishedSignal, this, &PropagateUploadFileNG::slotDeleteJobFinished);
            _jobs.append(job);
            job->start();
        }
        _serverChunks.clear();
        return;
    }

    startNextChunk();
}

void PropagateUploadFileNG::slotPropfindFinishedWithError()
{
    auto job = qobject_cast<LsColJob *>(sender());
    slotJobDestroyed(job); // remove it from the _jobs list
    QNetworkReply::NetworkError err = job->reply()->error();
    auto httpErrorCode = job->reply()->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    auto status = classifyError(err, httpErrorCode, &propagator()->_anotherSyncNeeded);
    if (status == SyncFileItem::FatalError) {
        _item->_requestId = job->requestId();
        propagator()->_activeJobList.removeOne(this);
        abortWithError(status, job->errorStringParsingBody());
        return;
    }
    startNewUpload();
}

void PropagateUploadFileNG::slotDeleteJobFinished()
{
    auto job = qobject_cast<DeleteJob *>(sender());
    ASSERT(job);
    _jobs.remove(_jobs.indexOf(job));

    QNetworkReply::NetworkError err = job->reply()->error();
    if (err != QNetworkReply::NoError && err != QNetworkReply::ContentNotFoundError) {
        const int httpStatus = job->reply()->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        SyncFileItem::Status status = classifyError(err, httpStatus);
        if (status == SyncFileItem::FatalError) {
            _item->_requestId = job->requestId();
            abortWithError(status, job->errorString());
            return;
        } else {
            qCWarning(lcPropagateUploadNG) << "DeleteJob errored out" << job->errorString() << job->reply()->url();
            _removeJobError = true;
            // Let the other jobs finish
        }
    }

    if (_jobs.isEmpty()) {
        propagator()->_activeJobList.removeOne(this);
        if (_removeJobError) {
            // There was an error removing some files, just start over
            startNewUpload();
        } else {
            startNextChunk();
        }
    }
}


void PropagateUploadFileNG::startNewUpload()
{
    ASSERT(propagator()->_activeJobList.count(this) == 1);
    Q_ASSERT(_item->_modtime > 0);
    if (_item->_modtime <= 0) {
        qCWarning(lcPropagateUpload()) << "invalid modified time" << _item->_file << _item->_modtime;
    }
    _transferId = uint(Utility::rand() ^ uint(_item->_modtime) ^ (uint(_fileToUpload._size) << 16) ^ qHash(_fileToUpload._file));
    _sent = 0;
    _currentChunk = 1; // Chunked upload v2: numbers range from 1 to 10000

    propagator()->reportProgress(*_item, 0);

    SyncJournalDb::UploadInfo pi;
    pi._valid = true;
    pi._transferid = _transferId;
    Q_ASSERT(_item->_modtime > 0);
    if (_item->_modtime <= 0) {
        qCWarning(lcPropagateUpload()) << "invalid modified time" << _item->_file << _item->_modtime;
    }
    pi._modtime = _item->_modtime;
    pi._contentChecksum = _item->_checksumHeader;
    pi._size = _item->_size;
    propagator()->_journal->setUploadInfo(_item->_file, pi);
    propagator()->_journal->commit("Upload info");
    QMap<QByteArray, QByteArray> headers;

    // But we should send the temporary (or something) one.
    headers["OC-Total-Length"] = QByteArray::number(_fileToUpload._size);
    headers["Destination"] = destinationHeader();
    const auto job = new MkColJob(propagator()->account(), chunkUploadFolderUrl(), headers, this);

    connect(job, &MkColJob::finishedWithError,
        this, &PropagateUploadFileNG::slotMkColFinished);
    connect(job, &MkColJob::finishedWithoutError,
        this, &PropagateUploadFileNG::slotMkColFinished);
    connect(job, &QObject::destroyed, this, &PropagateUploadFileCommon::slotJobDestroyed);
    job->start();
}

void PropagateUploadFileNG::slotMkColFinished()
{
    propagator()->_activeJobList.removeOne(this);
    auto job = qobject_cast<MkColJob *>(sender());
    slotJobDestroyed(job); // remove it from the _jobs list
    QNetworkReply::NetworkError err = job->reply()->error();
    _item->_httpErrorCode = job->reply()->attribute(QNetworkRequest::HttpStatusCodeAttribute).toUInt();

    if (err != QNetworkReply::NoError || _item->_httpErrorCode != 201) {
        _item->_requestId = job->requestId();
        SyncFileItem::Status status = classifyError(err, _item->_httpErrorCode,
            &propagator()->_anotherSyncNeeded);
        abortWithError(status, job->errorStringParsingBody());
        return;
    }
    startNextChunk();
}

void PropagateUploadFileNG::finishUpload()
{
    Q_ASSERT(_jobs.isEmpty()); // There should be no running job anymore
    _finished = true;

    // Finish with a MOVE
    // If we changed the file name, we must store the changed filename in the remote folder, not the original one.
    const auto destination = QDir::cleanPath(propagator()->account()->davUrl().path() + propagator()->fullRemotePath(_fileToUpload._file));
    auto headers = PropagateUploadFileCommon::headers();

    // "If-Match applies to the source, but we are interested in comparing the etag of the destination
    const auto ifMatch = headers.take(QByteArrayLiteral("If-Match"));
    if (!ifMatch.isEmpty()) {
        headers[QByteArrayLiteral("If")] = "<" + QUrl::toPercentEncoding(destination, "/") + "> ([" + ifMatch + "])";
    }

    if (!_transmissionChecksumHeader.isEmpty()) {
        qCInfo(lcPropagateUpload) << destination << _transmissionChecksumHeader;
        headers[checkSumHeaderC] = _transmissionChecksumHeader;
    }

    const auto fileSize = _fileToUpload._size;
    headers[QByteArrayLiteral("OC-Total-Length")] = QByteArray::number(fileSize);
    if (_item->_lockOwnerType == SyncFileItem::LockOwnerType::TokenLock &&
        _item->_locked == SyncFileItem::LockStatus::LockedItem &&
        _item->_instruction != CSYNC_INSTRUCTION_NEW &&
        _item->_instruction != CSYNC_INSTRUCTION_TYPE_CHANGE) {
        headers[QByteArrayLiteral("If")] = (QLatin1String("<") + propagator()->account()->davUrl().toString() + _fileToUpload._file + "> (<opaquelocktoken:" + _item->_lockToken.toUtf8() + ">)").toUtf8();
    }

    const auto job = new MoveJob(propagator()->account(), Utility::concatUrlPath(chunkUploadFolderUrl(), "/.file"), destination, headers, this);
    _jobs.append(job);
    connect(job, &MoveJob::finishedSignal, this, &PropagateUploadFileNG::slotMoveJobFinished);
    connect(job, &QObject::destroyed, this, &PropagateUploadFileCommon::slotJobDestroyed);
    propagator()->_activeJobList.append(this);
    adjustLastJobTimeout(job, fileSize);
    job->start();
    reportWaitingForServer(UploadProgress::Stage::ServerJoining);
    return;
}

void PropagateUploadFileNG::reportWaitingForServer(const UploadProgress::Stage stage)
{
    auto &progress = _item->_uploadProgress;
    if (progress.waitingSinceMsecs == 0) {
        progress.waitingSinceMsecs = QDateTime::currentMSecsSinceEpoch();
    }
    progress.stage = stage;
    progress.currentPiece = _currentChunk - 1;
    progress.pieceCount = progress.currentPiece;
    propagator()->reportProgress(*_item, _item->_size);
}

void PropagateUploadFileNG::startNextChunk()
{
    if (propagator()->_abortRequested) {
        return;
    }

    const auto fileSize = _fileToUpload._size;
    ENFORCE(fileSize >= _sent, "Sent data exceeds file size")
    // prevent situation that chunk size is bigger then required one to send
    _currentChunkSize = qMin(propagator()->_chunkSize, fileSize - _sent);

    if (_currentChunkSize == 0) {
        finishUpload();
        return;
    }

    const auto fileName = _fileToUpload._path;
    if (FileSystem::isFileLocked(fileName, FileSystem::LockMode::SharedRead)) {
        // If the file is currently locked, we want to retry the sync
        // when it becomes available again.
        Q_EMIT propagator()->seenLockedFile(fileName);

        // Soft error because this is likely caused by the user modifying his files while syncing
        abortWithError(SyncFileItem::FileLocked, tr("File is locked preventing syncing it", "Generic warning message when a locked file cannot be synced"));
        return;
    }
    auto device = std::make_unique<UploadDevice>(fileName, _sent, _currentChunkSize, &propagator()->_bandwidthManager);
    if (!device->open(QIODevice::ReadOnly)) {
        qCWarning(lcPropagateUploadNG) << "Could not prepare upload device: " << device->errorString();

        // Soft error because this is likely caused by the user modifying his files while syncing
        abortWithError(SyncFileItem::SoftError, device->errorString());
        return;
    }

    QMap<QByteArray, QByteArray> headers;
    headers["OC-Chunk-Offset"] = QByteArray::number(_sent);
    headers["Destination"] = destinationHeader();
    headers[QByteArrayLiteral("OC-Total-Length")] = QByteArray::number(fileSize);
    headers[QByteArrayLiteral("Content-Type")] = QByteArrayLiteral("application/octet-stream");

    _sent += _currentChunkSize;
    const auto url = chunkUrl(_currentChunk);

    // job takes ownership of device via a QScopedPointer. Job deletes itself when finishing
    const auto devicePtr = device.get(); // for connections later
    const auto job = new PUTFileJob(propagator()->account(), url, std::move(device), headers, _currentChunk, this);
    _jobs.append(job);
    connect(job, &PUTFileJob::finishedSignal, this, &PropagateUploadFileNG::slotPutFinished);
    connect(job, &PUTFileJob::uploadProgress,
        this, &PropagateUploadFileNG::slotUploadProgress);
    connect(job, &PUTFileJob::uploadProgress,
        devicePtr, &UploadDevice::slotJobUploadProgress);
    connect(job, &QObject::destroyed, this, &PropagateUploadFileCommon::slotJobDestroyed);
    job->start();
    propagator()->_activeJobList.append(this);

    const auto remainingAfterThisChunk = fileSize - _sent;
    const auto chunkSize = qMax(propagator()->_chunkSize, qint64{1});
    _item->_uploadProgress = {
        .stage = UploadProgress::Stage::SendingPieces,
        .currentPiece = _currentChunk,
        .pieceCount = _currentChunk + static_cast<int>((remainingAfterThisChunk + chunkSize - 1) / chunkSize),
    };
    propagator()->reportProgress(*_item, _sent - _currentChunkSize);
    _currentChunk++;
}

void PropagateUploadFileNG::slotPutFinished()
{
    auto *job = qobject_cast<PUTFileJob *>(sender());
    ASSERT(job);

    slotJobDestroyed(job); // remove it from the _jobs list

    propagator()->_activeJobList.removeOne(this);

    if (_finished) {
        // We have sent the finished signal already. We don't need to handle any remaining jobs
        return;
    }

    QNetworkReply::NetworkError err = job->reply()->error();

    if (err != QNetworkReply::NoError) {
        _item->_httpErrorCode = job->reply()->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        _item->_requestId = job->requestId();
        commonErrorHandling(job);
        const auto exceptionParsed = getExceptionFromReply(job->reply());
        _item->_errorExceptionName = exceptionParsed.first;
        _item->_errorExceptionMessage = exceptionParsed.second;
        return;
    }

    ENFORCE(_sent <= _fileToUpload._size, "can't send more than size");

    // Adjust the chunk size for the time taken.
    //
    // Dynamic chunk sizing is enabled if the server configured a
    // target duration for each chunk upload.
    auto targetDuration = propagator()->syncOptions()._targetChunkUploadDuration;
    if (targetDuration.count() > 0) {
        auto uploadTime = ++job->msSinceStart(); // add one to avoid div-by-zero
        qint64 predictedGoodSize = (_currentChunkSize * targetDuration) / uploadTime;

        // The whole targeting is heuristic. The predictedGoodSize will fluctuate
        // quite a bit because of external factors (like available bandwidth)
        // and internal factors (like number of parallel uploads).
        //
        // We use an exponential moving average here as a cheap way of smoothing
        // the chunk sizes a bit.
        qint64 targetSize = propagator()->_chunkSize / 2 + predictedGoodSize / 2;

        // Adjust the dynamic chunk size _chunkSize used for sizing of the item's chunks to be send
        propagator()->_chunkSize = ::qBound(propagator()->syncOptions().minChunkSize(), targetSize, propagator()->syncOptions().maxChunkSize());

        qCInfo(lcPropagateUploadNG) << "Chunked upload of" << _currentChunkSize << "bytes took" << uploadTime.count()
                                  << "ms, desired is" << targetDuration.count() << "ms, expected good chunk size is"
                                  << predictedGoodSize << "bytes and nudged next chunk size to "
                                  << propagator()->_chunkSize << "bytes";
    }

    _finished = _sent == _item->_size;

    // Check if the file still exists
    const QString fullFilePath(propagator()->fullLocalPath(_item->_file));
    if (!FileSystem::fileExists(fullFilePath)) {
        if (!_finished) {
            abortWithError(SyncFileItem::SoftError, tr("The local file was removed during sync."));
            return;
        } else {
            propagator()->_anotherSyncNeeded = true;
        }
    }

    // Check whether the file changed since discovery - this acts on the original file.
    Q_ASSERT(_item->_modtime > 0);
    if (_item->_modtime <= 0) {
        qCWarning(lcPropagateUpload()) << "invalid modified time" << _item->_file << _item->_modtime;
    }
    if (!FileSystem::verifyFileUnchanged(fullFilePath, _item->_size, _item->_modtime)) {
        propagator()->_anotherSyncNeeded = true;
        if (!_finished) {
            abortWithError(SyncFileItem::SoftError, tr("Local file changed during sync."));
            return;
        }
    }

    if (!_finished) {
        // Deletes an existing blacklist entry on successful chunk upload
        if (_item->_hasBlacklistEntry) {
            propagator()->_journal->wipeErrorBlacklistEntry(_item->_file);
            _item->_hasBlacklistEntry = false;
        }

        // Reset the error count on successful chunk upload
        auto uploadInfo = propagator()->_journal->getUploadInfo(_item->_file);
        uploadInfo._errorCount = 0;
        propagator()->_journal->setUploadInfo(_item->_file, uploadInfo);
        propagator()->_journal->commit("Upload info");
    }
    startNextChunk();
}

void PropagateUploadFileNG::slotMoveJobFinished()
{
    propagator()->_activeJobList.removeOne(this);
    auto job = qobject_cast<MoveJob *>(sender());
    slotJobDestroyed(job); // remove it from the _jobs list
    QNetworkReply::NetworkError err = job->reply()->error();
    _item->_httpErrorCode = job->reply()->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    _item->_responseTimeStamp = job->responseTimestamp();
    _item->_requestId = job->requestId();

    if (err != QNetworkReply::NoError) {
        if (_item->_httpErrorCode == 524 || _item->_httpErrorCode == 504) {
            // A proxy gave up waiting, but the server usually keeps assembling the file.
            qCWarning(lcPropagateUploadNG) << "Final MOVE of" << _item->_file << "timed out at a proxy with HTTP" << _item->_httpErrorCode
                                           << "; checking whether the server finished assembling the file";
            _moveTimeoutError = job->errorString();
            _assembledFileChecks = 0;
            _item->_uploadProgress.proxyStatusCode = _item->_httpErrorCode;
            // The server may still be reading the chunks. Forget this upload so that no later
            // sync deletes its chunk folder (or resumes into it) while the assembly runs: that
            // once truncated a 4.5 GB file to its first chunk. The server cleans up the folder.
            propagator()->_journal->setUploadInfo(_item->_file, SyncJournalDb::UploadInfo());
            propagator()->_activeJobList.append(this);
            checkAssembledFileOnServer();
            return;
        }
        commonErrorHandling(job);
        const auto exceptionParsed = getExceptionFromReply(job->reply());
        _item->_errorExceptionName = exceptionParsed.first;
        _item->_errorExceptionMessage = exceptionParsed.second;
        return;
    }

    if (_item->_httpErrorCode == 202) {
        QString path = QString::fromUtf8(job->reply()->rawHeader("OC-JobStatus-Location"));
        if (path.isEmpty()) {
            done(SyncFileItem::NormalError, tr("Poll URL missing"));
            return;
        }
        _finished = true;
        startPollJob(path);
        return;
    }

    if (_item->_httpErrorCode != 201 && _item->_httpErrorCode != 204) {
        abortWithError(SyncFileItem::NormalError, tr("Unexpected return code from server (%1)").arg(_item->_httpErrorCode));
        return;
    }

    QByteArray fid = job->reply()->rawHeader("OC-FileID");
    if (fid.isEmpty()) {
        qCWarning(lcPropagateUploadNG) << "Server did not return a OC-FileID" << _item->_file;
        abortWithError(SyncFileItem::NormalError, tr("Missing File ID from server"));
        return;
    } else {
        // the old file id should only be empty for new files uploaded
        if (!_item->_fileId.isEmpty() && _item->_fileId != fid) {
            qCWarning(lcPropagateUploadNG) << "File ID changed!" << _item->_fileId << fid;
        }
        _item->_fileId = fid;
    }

    if (SyncJournalFileRecord oldRecord; propagator()->_journal->getFileRecord(_item->destination(), &oldRecord) && oldRecord.isValid()) {
        if (oldRecord._etag != _item->_etag) {
            _item->updateLockStateFromDbRecord(oldRecord);
        }
    }

    _item->_etag = getEtagFromReply(job->reply());

    if (_item->_etag.isEmpty()) {
        qCWarning(lcPropagateUploadNG) << "Server did not return an ETAG" << _item->_file;
        const auto errorMessage = _item->isDirectory() ? tr("Folder is not accessible on the server.", "server error")
                                                       : tr("File is not accessible on the server.", "server error");
        abortWithError(SyncFileItem::NormalError, errorMessage);
        return;
    }
    finalize();
}

void PropagateUploadFileNG::checkAssembledFileOnServer()
{
    if (propagator()->_abortRequested) {
        propagator()->_activeJobList.removeOne(this);
        return;
    }

    ++_assembledFileChecks;
    _item->_uploadProgress.serverCheck = _assembledFileChecks;
    reportWaitingForServer(UploadProgress::Stage::CheckingServer);
    const auto remotePath = propagator()->fullRemotePath(_fileToUpload._file);
    qCInfo(lcPropagateUploadNG) << "Checking the server for the assembled file" << remotePath << "attempt" << _assembledFileChecks;

    const auto job = new PropfindJob(propagator()->account(), remotePath, this);
    job->setProperties({QByteArrayLiteral("getetag"),
                        QByteArrayLiteral("getcontentlength"),
                        QByteArrayLiteral("getlastmodified"),
                        QByteArrayLiteral("http://owncloud.org/ns:id"),
                        QByteArrayLiteral("http://owncloud.org/ns:checksums")});
    connect(job, &PropfindJob::result, this, [this](const QVariantMap &properties) {
        if (!serverFileMatchesUpload(properties)) {
            retryAssembledFileCheckOrFail();
            return;
        }

        qCInfo(lcPropagateUploadNG) << "The server finished assembling" << _item->_file << "after the proxy timeout; treating the upload as done";
        propagator()->_activeJobList.removeOne(this);

        const auto fileId = properties.value(QStringLiteral("id")).toByteArray();
        if (!_item->_fileId.isEmpty() && _item->_fileId != fileId) {
            qCWarning(lcPropagateUploadNG) << "File ID changed!" << _item->_fileId << fileId;
        }
        _item->_fileId = fileId;

        if (SyncJournalFileRecord oldRecord; propagator()->_journal->getFileRecord(_item->destination(), &oldRecord) && oldRecord.isValid()) {
            if (oldRecord._etag != _item->_etag) {
                _item->updateLockStateFromDbRecord(oldRecord);
            }
        }
        _item->_etag = parseEtag(properties.value(QStringLiteral("getetag")).toByteArray().constData());
        _item->_httpErrorCode = 201;

        finalize();
    });
    connect(job, &PropfindJob::finishedWithError, this, [this](QNetworkReply *reply) {
        qCInfo(lcPropagateUploadNG) << "The assembled file is not on the server yet" << _item->_file
                                    << (reply ? reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() : 0);
        retryAssembledFileCheckOrFail();
    });
    job->start();
}

bool PropagateUploadFileNG::serverFileMatchesUpload(const QVariantMap &properties) const
{
    const auto etag = properties.value(QStringLiteral("getetag")).toString();
    const auto fileId = properties.value(QStringLiteral("id")).toString();
    if (etag.isEmpty() || fileId.isEmpty()) {
        qCInfo(lcPropagateUploadNG) << "Server file has no etag or file id yet" << _item->_file;
        return false;
    }

    bool sizeOk = false;
    const auto size = properties.value(QStringLiteral("getcontentlength")).toString().toLongLong(&sizeOk);
    if (!sizeOk || size != _fileToUpload._size) {
        qCInfo(lcPropagateUploadNG) << "Server file size" << size << "does not match the upload" << _fileToUpload._size << _item->_file;
        return false;
    }

    // The checksum we sent with the MOVE is stored by the server, so it tells our upload apart
    // from an older file of the same size. Without one, fall back to the modification time.
    const auto serverChecksums = properties.value(QStringLiteral("checksums")).toString();
    if (!_transmissionChecksumHeader.isEmpty() && !serverChecksums.isEmpty()) {
        const auto matches = serverChecksums.contains(QString::fromLatin1(_transmissionChecksumHeader), Qt::CaseInsensitive);
        if (!matches) {
            qCInfo(lcPropagateUploadNG) << "Server file checksum" << serverChecksums << "does not match the upload" << _transmissionChecksumHeader << _item->_file;
        }
        return matches;
    }

    // Qt's RFC 2822 parser does not accept the "GMT" zone that WebDAV servers send.
    auto lastModifiedValue = properties.value(QStringLiteral("getlastmodified")).toString();
    lastModifiedValue.replace(QStringLiteral("GMT"), QStringLiteral("+0000"));
    const auto lastModified = QDateTime::fromString(lastModifiedValue, Qt::RFC2822Date);
    const auto mtimeMatches = lastModified.isValid() && lastModified.toSecsSinceEpoch() == static_cast<qint64>(_item->_modtime);
    if (!mtimeMatches) {
        qCInfo(lcPropagateUploadNG) << "Server file modification time" << lastModified << "does not match the upload" << _item->_modtime << _item->_file;
    }
    return mtimeMatches;
}

void PropagateUploadFileNG::retryAssembledFileCheckOrFail()
{
    // The server assembles roughly as fast as it can copy the file, so a few minutes covers
    // files of many gigabytes. If it still is not there, the next sync will look again.
    constexpr auto maxChecks = UploadProgress::maxServerChecks;
    constexpr auto checkInterval = UploadProgress::serverCheckInterval;

    if (_assembledFileChecks < maxChecks && !propagator()->_abortRequested) {
        QTimer::singleShot(checkInterval, this, &PropagateUploadFileNG::checkAssembledFileOnServer);
        return;
    }

    propagator()->_activeJobList.removeOne(this);
    qCWarning(lcPropagateUploadNG) << "The assembled file did not show up on the server after the proxy timeout" << _item->_file;
    abortWithError(SyncFileItem::NormalError,
                   tr("%1 The file had not appeared on the server after %2 minutes of checking; the next sync will check again.")
                       .arg(_moveTimeoutError)
                       .arg(std::chrono::duration_cast<std::chrono::minutes>(maxChecks * checkInterval).count()));
}

void PropagateUploadFileNG::slotUploadProgress(qint64 sent, qint64 total)
{
    // Completion is signaled with sent=0, total=0; avoid accidentally
    // resetting progress due to the sent being zero by ignoring it.
    // finishedSignal() is bound to be emitted soon anyway.
    // See https://bugreports.qt.io/browse/QTBUG-44782.
    if (sent == 0 && total == 0) {
        return;
    }
    propagator()->reportProgress(*_item, _sent + sent - total);
}

void PropagateUploadFileNG::abort(PropagatorJob::AbortType abortType)
{
    abortNetworkJobs(
        abortType,
        [abortType](AbstractNetworkJob *job) {
            return abortType != AbortType::Asynchronous || !qobject_cast<MoveJob *>(job);
        });
}

}
