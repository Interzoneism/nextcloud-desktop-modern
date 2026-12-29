/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "transferlistmodel.h"

#include "common/utility.h"
#include "progressdispatcher.h"

#include <algorithm>
#include <tuple>

using namespace Qt::StringLiterals;

namespace OCC::Modern
{

namespace
{
constexpr auto msecsPerSecond = 1000;
const auto detailSeparator = u" · "_s;
}

bool TransferListModel::Transfer::isWaitingForServer() const
{
    switch (uploadProgress.stage) {
    case UploadProgress::Stage::ServerJoining:
    case UploadProgress::Stage::CheckingServer:
        return true;
    case UploadProgress::Stage::Transferring:
        return isUpload && size > 0 && completed >= size;
    case UploadProgress::Stage::Preparing:
    case UploadProgress::Stage::SendingPieces:
        break;
    }
    return false;
}

QList<TransferListModel::Transfer> TransferListModel::transfersOf(const QString &folderId, const ProgressInfo &progress)
{
    auto transfers = QList<Transfer>{};
    for (const auto &current : progress._currentItems) {
        const auto &item = current._item;
        if (!ProgressInfo::isSizeDependent(item)) {
            continue;
        }

        const auto estimates = current._progress.estimates();
        const auto path = item.destination();
        transfers.append({
            .id = folderId + u'/' + path,
            .fileName = path.mid(path.lastIndexOf(u'/') + 1),
            .isUpload = item._direction == SyncFileItem::Up,
            .size = item._size,
            .completed = current._progress.completed(),
            .bytesPerSecond = estimates.estimatedBandwidth,
            .remainingMsecs = static_cast<qint64>(estimates.estimatedEta),
            .uploadProgress = item._uploadProgress,
        });
    }
    return transfers;
}

void TransferListModel::update(QList<Transfer> transfers, const qint64 nowMsecs)
{
    const auto waitingForServer = !transfers.isEmpty() && std::ranges::all_of(transfers, &Transfer::isWaitingForServer);

    auto ids = QSet<QString>{};
    for (const auto &transfer : std::as_const(transfers)) {
        ids.insert(transfer.id);
    }
    if (!_showNewTransfers) {
        transfers.removeIf([this](const Transfer &transfer) {
            return !_knownIds.contains(transfer.id);
        });
    }
    _knownIds = ids;
    _showNewTransfers = false;

    std::ranges::sort(transfers, {}, [](const Transfer &transfer) {
        return std::tuple(!transfer.isWaitingForServer(), -transfer.size, transfer.id);
    });

    auto rows = QList<Row>{};
    for (const auto &transfer : std::as_const(transfers).first(qMin(transfers.size(), qsizetype{maxRows}))) {
        rows.append(describe(transfer, nowMsecs));
    }

    if (std::ranges::equal(rows, _rows, {}, &Row::id, &Row::id)) {
        _rows = rows;
        if (!_rows.isEmpty()) {
            Q_EMIT dataChanged(index(0), index(count() - 1));
        }
    } else {
        beginResetModel();
        _rows = rows;
        endResetModel();
    }
    _hiddenCount = static_cast<int>(transfers.size() - rows.size());
    _waitingForServer = waitingForServer;
    Q_EMIT transfersChanged();
}

void TransferListModel::clear()
{
    update({}, 0);
    _showNewTransfers = true;
}

TransferListModel::Row TransferListModel::describe(const Transfer &transfer, const qint64 nowMsecs)
{
    auto row = Row{};
    row.id = transfer.id;
    row.fileName = transfer.fileName;
    row.progress = transfer.size > 0 ? qBound(0.0, static_cast<double>(transfer.completed) / static_cast<double>(transfer.size), 1.0) : 0.0;
    row.waiting = transfer.isWaitingForServer();
    if (row.waiting) {
        describeWaiting(transfer, nowMsecs, row);
        return row;
    }

    const auto &upload = transfer.uploadProgress;
    if (upload.stage == UploadProgress::Stage::Preparing) {
        row.status = tr("Preparing to upload");
        row.detail = tr("Reading the file on this computer (%1)").arg(Utility::octetsToString(transfer.size));
        return row;
    }

    if (upload.stage == UploadProgress::Stage::SendingPieces && upload.pieceCount > 1) {
        row.status = upload.currentPiece < upload.pieceCount
            //: %1 is the number of the piece being sent, %2 the estimated number of pieces, e.g. "Uploading piece 12 of about 46"
            ? tr("Uploading piece %1 of about %2").arg(upload.currentPiece).arg(upload.pieceCount)
            //: %1 is the number of the piece being sent, e.g. "Uploading the last piece (46)"
            : tr("Uploading the last piece (%1)").arg(upload.currentPiece);
    } else {
        row.status = transfer.isUpload ? tr("Uploading") : tr("Downloading");
    }
    row.detail = transferDetail(transfer);
    return row;
}

QString TransferListModel::transferDetail(const Transfer &transfer)
{
    //: %1 is the transferred size, %2 the size of the file, e.g. "1.2 GB of 4.7 GB"
    auto parts = QStringList{tr("%1 of %2").arg(Utility::octetsToString(transfer.completed), Utility::octetsToString(transfer.size))};
    if (transfer.bytesPerSecond > 0) {
        //: %1 is a data size, e.g. "23 MB/s"
        parts.append(tr("%1/s").arg(Utility::octetsToString(transfer.bytesPerSecond)));
        if (transfer.remainingMsecs > 0) {
            //: %1 is a duration, e.g. "2 minutes left"
            parts.append(tr("%1 left").arg(Utility::durationToDescriptiveString1(transfer.remainingMsecs)));
        }
    }
    return parts.join(detailSeparator);
}

void TransferListModel::describeWaiting(const Transfer &transfer, const qint64 nowMsecs, Row &row)
{
    const auto &upload = transfer.uploadProgress;
    const auto size = Utility::octetsToString(transfer.size);
    if (upload.pieceCount > 1) {
        //: %1 is the number of pieces, %2 the size of the file, e.g. "All 46 pieces uploaded (4.7 GB)"
        row.completedStep = tr("All %1 pieces uploaded (%2)").arg(upload.pieceCount).arg(size);
    } else {
        //: %1 is the size of the file, e.g. "All data uploaded (4.7 GB)"
        row.completedStep = tr("All data uploaded (%1)").arg(size);
    }

    const auto waitedSeconds = upload.waitingSinceMsecs > 0 ? (nowMsecs - upload.waitingSinceMsecs) / msecsPerSecond : 0;
    if (waitedSeconds > 0) {
        //: %1 is a duration, e.g. "Waiting for 2 minutes 10 seconds"
        row.detail = tr("Waiting for %1").arg(Utility::durationToDescriptiveString2(waitedSeconds * msecsPerSecond));
    }

    switch (upload.stage) {
    case UploadProgress::Stage::ServerJoining:
        row.status = tr("Your server is putting the file together");
        row.note = tr("This can take a few minutes for a large file. Keep the app running and don't pause sync.");
        break;
    case UploadProgress::Stage::CheckingServer: {
        row.status = tr("Checking if your server has finished the file");
        //: %1 is the number of the current check, %2 the highest number of checks, e.g. "check 4 of 20"
        const auto check = tr("check %1 of %2").arg(upload.serverCheck).arg(UploadProgress::maxServerChecks);
        row.detail = row.detail.isEmpty() ? check : QStringList{row.detail, check}.join(detailSeparator);
        //: %1 is an HTTP status code, %2 a number of seconds, e.g. "... (error 524) ... every 15 seconds ..."
        row.note = tr("The connection timed out (error %1), but the server usually keeps working. The app looks for the file every %2 seconds. "
                      "Keep it running and don't pause sync.")
                       .arg(upload.proxyStatusCode)
                       .arg(UploadProgress::serverCheckInterval.count());
        break;
    }
    case UploadProgress::Stage::Transferring:
    case UploadProgress::Stage::Preparing:
    case UploadProgress::Stage::SendingPieces:
        row.status = tr("Waiting for your server to confirm the file");
        break;
    }
}

int TransferListModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : count();
}

QVariant TransferListModel::data(const QModelIndex &index, const int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid | CheckIndexOption::ParentIsInvalid)) {
        return {};
    }

    const auto &row = _rows.at(index.row());
    switch (role) {
    case FileNameRole:
        return row.fileName;
    case CompletedStepRole:
        return row.completedStep;
    case StatusRole:
        return row.status;
    case DetailRole:
        return row.detail;
    case NoteRole:
        return row.note;
    case ProgressRole:
        return row.progress;
    case WaitingRole:
        return row.waiting;
    default:
        return {};
    }
}

QHash<int, QByteArray> TransferListModel::roleNames() const
{
    return {
        {FileNameRole, "fileName"_ba},
        {CompletedStepRole, "completedStep"_ba},
        {StatusRole, "status"_ba},
        {DetailRole, "detail"_ba},
        {NoteRole, "note"_ba},
        {ProgressRole, "progress"_ba},
        {WaitingRole, "waiting"_ba},
    };
}

int TransferListModel::count() const
{
    return static_cast<int>(_rows.size());
}

int TransferListModel::hiddenCount() const
{
    return _hiddenCount;
}

bool TransferListModel::waitingForServer() const
{
    return _waitingForServer;
}

}
