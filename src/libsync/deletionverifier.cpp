/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "deletionverifier.h"

#include "account.h"
#include "common/utility.h"
#include "networkjobs.h"

#include <QLoggingCategory>
#include <QNetworkReply>

using namespace Qt::StringLiterals;

namespace OCC
{

Q_LOGGING_CATEGORY(lcDeletionVerifier, "nextcloud.sync.safety.deletionverifier", QtInfoMsg)

namespace
{

QString trimSlashes(QString path)
{
    while (path.startsWith(u'/')) {
        path.remove(0, 1);
    }
    while (path.endsWith(u'/')) {
        path.chop(1);
    }
    return path;
}

}

DeletionVerifier::DeletionVerifier(AccountPtr account, const QString &remoteFolder, QObject *parent)
    : QObject(parent)
    , _account(std::move(account))
    , _remoteFolder(remoteFolder)
{
}

void DeletionVerifier::start(const QList<Candidate> &candidates)
{
    _candidates = candidates;
    const auto trashPath = u"/remote.php/dav/trashbin/%1/trash"_s.arg(_account->davUser());
    _job = new LsColJob(_account, Utility::concatUrlPath(_account->url(), trashPath));
    _job->setProperties({
        "resourcetype",
        "http://owncloud.org/ns:id",
        "http://owncloud.org/ns:fileid",
        "http://nextcloud.org/ns:trashbin-original-location",
        "http://nextcloud.org/ns:trashbin-deletion-time",
        "http://nextcloud.org/ns:trashbin-deleted-by-id",
    });
    connect(_job, &LsColJob::directoryListingIterated, this, [this](const QString &, const QMap<QString, QString> &properties) {
        auto entry = TrashEntry{};
        if (trashEntryFromProperties(properties, &entry)) {
            _trash.append(entry);
        }
    });
    connect(_job, &LsColJob::finishedWithoutError, this, [this] {
        judgeAll(true);
    });
    connect(_job, &LsColJob::finishedWithError, this, [this](QNetworkReply *reply) {
        qCWarning(lcDeletionVerifier) << "Could not read the trash bin:" << (reply ? reply->errorString() : QString());
        judgeAll(false);
    });
    _job->start();
}

void DeletionVerifier::abort()
{
    if (_job) {
        disconnect(_job, nullptr, this, nullptr);
        if (_job->reply()) {
            _job->reply()->abort();
        }
    }
}

bool DeletionVerifier::hasResultFor(const QString &path) const
{
    return _results.contains(path);
}

QByteArray DeletionVerifier::numericFileId(const QByteArray &fileId)
{
    auto digits = 0;
    while (digits < fileId.size() && fileId.at(digits) >= '0' && fileId.at(digits) <= '9') {
        ++digits;
    }
    auto number = fileId.left(digits);
    while (number.size() > 1 && number.startsWith('0')) {
        number.remove(0, 1);
    }
    return number;
}

DeletionVerifier::Result DeletionVerifier::resultFor(const QString &path) const
{
    return _results.value(path);
}

DeletionVerifier::Result DeletionVerifier::judge(const Candidate &candidate, const QString &remoteFolder, const QList<TrashEntry> &trash)
{
    const auto folder = trimSlashes(remoteFolder);
    const auto serverPath = folder.isEmpty() ? candidate.path : QString(folder + u'/' + candidate.path);
    for (const auto &entry : trash) {
        // The trash bin keeps an item's file id; the location is the fallback for servers that do not report it.
        const auto candidateId = numericFileId(candidate.fileId);
        const auto entryId = numericFileId(entry.fileId);
        const auto sameItem = !candidateId.isEmpty() && !entryId.isEmpty() ? candidateId == entryId : trimSlashes(entry.originalLocation) == serverPath;
        if (sameItem) {
            return {Verdict::DeletedByPerson, entry};
        }
    }
    return {Verdict::Lost, {}};
}

bool DeletionVerifier::trashEntryFromProperties(const QMap<QString, QString> &properties, TrashEntry *entry)
{
    const auto originalLocation = properties.value(u"trashbin-original-location"_s);
    if (originalLocation.isEmpty()) {
        return false;
    }
    entry->originalLocation = originalLocation;
    entry->fileId = properties.value(u"id"_s).toUtf8();
    if (entry->fileId.isEmpty()) {
        entry->fileId = properties.value(u"fileid"_s).toUtf8();
    }
    entry->deletedBy = properties.value(u"trashbin-deleted-by-id"_s);
    entry->deletionTime = properties.value(u"trashbin-deletion-time"_s).toLongLong();
    return true;
}

void DeletionVerifier::judgeAll(const bool trashReadable)
{
    for (const auto &candidate : std::as_const(_candidates)) {
        _results.insert(candidate.path, trashReadable ? judge(candidate, _remoteFolder, _trash) : Result{});
    }
    Q_EMIT finished();
}

}
