/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#pragma once

#include "uploadprogress.h"

#include <QAbstractListModel>
#include <QList>
#include <QSet>
#include <QString>

namespace OCC
{
class ProgressInfo;
}

namespace OCC::Modern
{

/**
 * @brief The files being uploaded or downloaded, each with a plain-language description of its current step.
 *
 * Files waiting for the server come first, then the largest ones. Only the first maxRows files are rows;
 * hiddenCount tells how many more there are.
 */
class TransferListModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY transfersChanged)
    Q_PROPERTY(int hiddenCount READ hiddenCount NOTIFY transfersChanged)
    Q_PROPERTY(bool waitingForServer READ waitingForServer NOTIFY transfersChanged)

public:
    enum Role {
        FileNameRole = Qt::UserRole + 1,
        /// Step that is already done, or empty.
        CompletedStepRole,
        /// What happens right now.
        StatusRole,
        /// Amounts, speed and time.
        DetailRole,
        /// Explanation and advice while waiting for the server, or empty.
        NoteRole,
        /// Sent or received part of the file, from 0 to 1.
        ProgressRole,
        WaitingRole,
    };
    Q_ENUM(Role)

    struct Transfer {
        /// Identifies the transfer between updates.
        QString id;
        QString fileName;
        bool isUpload = false;
        qint64 size = 0;
        qint64 completed = 0;
        qint64 bytesPerSecond = 0;
        qint64 remainingMsecs = 0;
        UploadProgress uploadProgress = {};

        /// All data is sent and only the server has work left.
        [[nodiscard]] bool isWaitingForServer() const;
    };

    static constexpr int maxRows = 2;

    using QAbstractListModel::QAbstractListModel;

    /// The file transfers in @p progress; deletions, moves and folders are left out.
    [[nodiscard]] static QList<Transfer> transfersOf(const QString &folderId, const ProgressInfo &progress);

    /**
     * Shows @p transfers with waiting times relative to @p nowMsecs.
     *
     * A transfer that was not part of the previous update stays hidden until the next one, so that small
     * files do not flash by. After clear(), all transfers show at once.
     */
    void update(QList<Transfer> transfers, qint64 nowMsecs);
    void clear();

    [[nodiscard]] int rowCount(const QModelIndex &parent = {}) const override;
    [[nodiscard]] QVariant data(const QModelIndex &index, int role) const override;
    [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

    [[nodiscard]] int count() const;
    [[nodiscard]] int hiddenCount() const;
    /// True when every transfer waits for the server, so nothing is being sent or received.
    [[nodiscard]] bool waitingForServer() const;

Q_SIGNALS:
    void transfersChanged();

private:
    struct Row {
        QString id;
        QString fileName;
        QString completedStep;
        QString status;
        QString detail;
        QString note;
        double progress = 0.0;
        bool waiting = false;
    };

    [[nodiscard]] static Row describe(const Transfer &transfer, qint64 nowMsecs);
    [[nodiscard]] static QString transferDetail(const Transfer &transfer);
    static void describeWaiting(const Transfer &transfer, qint64 nowMsecs, Row &row);

    QList<Row> _rows;
    QSet<QString> _knownIds;
    int _hiddenCount = 0;
    bool _waitingForServer = false;
    bool _showNewTransfers = true;
};

}
