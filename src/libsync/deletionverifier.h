/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#pragma once

#include "accountfwd.h"
#include "owncloudlib.h"

#include <QHash>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QString>

namespace OCC
{

class LsColJob;

/**
 * @brief Checks with the server's trash bin whether a person deleted the items that are gone from the server.
 *
 * A file that a person deletes on the web, or with another client, goes to the trash bin. A file
 * that is gone without being in the trash bin was lost some other way, for example by a failed
 * upload, a restored server backup or a storage problem; the sync must not mirror that loss.
 */
class OWNCLOUDSYNC_EXPORT DeletionVerifier : public QObject
{
    Q_OBJECT

public:
    /** An item the server no longer has, as the sync journal knows it. */
    struct Candidate {
        /** Path relative to the sync folder. */
        QString path;
        /** The server's `oc:id` of the item, from the sync journal. */
        QByteArray fileId;
    };

    struct TrashEntry {
        /** Path relative to the user's files, e.g. `Documents/report.pdf`. */
        QString originalLocation;
        QByteArray fileId;
        QString deletedBy;
        qint64 deletionTime = 0;
    };

    enum class Verdict {
        /** In the trash bin: a person deleted it. */
        DeletedByPerson,
        /** Not in the trash bin: nobody deleted it. */
        Lost,
        /** The trash bin could not be read, so nothing is known. */
        Unknown,
    };

    struct Result {
        Verdict verdict = Verdict::Unknown;
        TrashEntry entry;
    };

    /**
     * @param remoteFolder the sync folder's path on the server, such as `/` or `/Documents/`
     */
    DeletionVerifier(AccountPtr account, const QString &remoteFolder, QObject *parent = nullptr);

    /** @brief Reads the trash bin once and judges every candidate, then emits finished(). */
    void start(const QList<Candidate> &candidates);
    void abort();

    [[nodiscard]] bool hasResultFor(const QString &path) const;
    [[nodiscard]] Result resultFor(const QString &path) const;

    /** @brief The numeric part of an `oc:id` value, such as `123` for `00000123ocabcdef`. */
    [[nodiscard]] static QByteArray numericFileId(const QByteArray &fileId);

    /** @brief Judges one candidate against the trash bin's entries. */
    [[nodiscard]] static Result judge(const Candidate &candidate, const QString &remoteFolder, const QList<TrashEntry> &trash);

    /** @brief Turns one trash bin listing response into an entry; returns false for the trash bin itself. */
    [[nodiscard]] static bool trashEntryFromProperties(const QMap<QString, QString> &properties, TrashEntry *entry);

Q_SIGNALS:
    void finished();

private:
    void judgeAll(bool trashReadable);

    AccountPtr _account;
    QString _remoteFolder;
    QList<Candidate> _candidates;
    QList<TrashEntry> _trash;
    QHash<QString, Result> _results;
    QPointer<LsColJob> _job;
};

}
