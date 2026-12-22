/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "syncenginetestutils.h"

#include "configfile.h"
#include "deletionverifier.h"
#include "localdeletion.h"
#include "syncactionlog.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QtTest>

using namespace OCC;
using namespace Qt::StringLiterals;

namespace
{

QList<QJsonObject> actionLogEntries()
{
    QFile file(SyncActionLog::currentFilePath());
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    auto entries = QList<QJsonObject>{};
    while (!file.atEnd()) {
        entries.append(QJsonDocument::fromJson(file.readLine()).object());
    }
    return entries;
}

bool hasActionLogEntry(const QString &path, const QString &outcome)
{
    const auto entries = actionLogEntries();
    return std::ranges::any_of(entries, [&](const QJsonObject &entry) {
        return entry.value(u"path"_s).toString() == path && entry.value(u"outcome"_s).toString() == outcome;
    });
}

bool hasAction(const QString &path, const QString &action)
{
    const auto entries = actionLogEntries();
    return std::ranges::any_of(entries, [&](const QJsonObject &entry) {
        return entry.value(u"path"_s).toString() == path && entry.value(u"action"_s).toString() == action;
    });
}

struct FakeTrashItem {
    QString originalLocation;
    QByteArray fileId;
};

/** Answers the server trash bin listing with the given items; everything else goes to the fake server. */
void serveTrashBin(FakeFolder &fakeFolder, const QList<FakeTrashItem> &items)
{
    fakeFolder.setServerOverride([items](QNetworkAccessManager::Operation op, const QNetworkRequest &request, QIODevice *) -> QNetworkReply * {
        const auto verb = request.attribute(QNetworkRequest::CustomVerbAttribute).toString();
        const auto path = request.url().path();
        if (verb != u"PROPFIND"_s || !path.contains(u"/trashbin/"_s)) {
            return nullptr;
        }
        auto body = QByteArray{R"(<?xml version="1.0"?><d:multistatus xmlns:d="DAV:" xmlns:oc="http://owncloud.org/ns" xmlns:nc="http://nextcloud.org/ns">)"};
        body += "<d:response><d:href>" + path.toUtf8() + "/</d:href><d:propstat><d:prop><d:resourcetype><d:collection/></d:resourcetype></d:prop>"
                "<d:status>HTTP/1.1 200 OK</d:status></d:propstat></d:response>";
        auto index = 0;
        for (const auto &item : items) {
            body += "<d:response><d:href>" + path.toUtf8() + "/item.d" + QByteArray::number(++index) + "</d:href><d:propstat><d:prop>"
                    "<d:resourcetype/><oc:fileid>" + item.fileId + "</oc:fileid>"
                    "<nc:trashbin-original-location>" + item.originalLocation.toUtf8() + "</nc:trashbin-original-location>"
                    "<nc:trashbin-deletion-time>1765000000</nc:trashbin-deletion-time>"
                    "<nc:trashbin-deleted-by-id>admin</nc:trashbin-deleted-by-id>"
                    "</d:prop><d:status>HTTP/1.1 200 OK</d:status></d:propstat></d:response>";
        }
        body += "</d:multistatus>";
        auto reply = new FakePayloadReply(op, request, body, nullptr);
        reply->_httpStatusCode = 207;
        reply->_additionalHeaders.insert(QNetworkRequest::ContentTypeHeader, "application/xml; charset=utf-8");
        return reply;
    });
}

QByteArray numericId(const QByteArray &ocId)
{
    return DeletionVerifier::numericFileId(ocId);
}

}

/**
 * Sync must never lose a local file: files the server removed are kept in the backup folder,
 * and files the client never uploaded, or that changed, are uploaded instead of removed.
 */
class TestSyncSafety : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void testRemovedFileGoesToBackup()
    {
        FakeFolder fakeFolder{FileInfo::A12_B12_C12_S12()};
        QVERIFY(QFileInfo::exists(fakeFolder.localPath() + u"A/a1"_s));

        fakeFolder.remoteModifier().remove(u"A/a1"_s);
        QVERIFY(fakeFolder.syncOnce());

        QVERIFY(!QFileInfo::exists(fakeFolder.localPath() + u"A/a1"_s));
        QVERIFY(QFileInfo::exists(fakeFolder.backupPathOf(u"A/a1"_s)));
        QCOMPARE(fakeFolder.currentLocalState(), fakeFolder.currentRemoteState());
        QVERIFY(hasActionLogEntry(u"A/a1"_s, u"removed"_s));
    }

    // A server version far smaller than the local file looks like a broken upload on the
    // server (a 4.5 GB video once became a single 100 MiB chunk). Keep the local file.
    void testMuchSmallerServerVersionKeepsLocalFile()
    {
        FakeFolder fakeFolder{FileInfo::A12_B12_C12_S12()};
        constexpr qint64 bigSize = 4 * 1024 * 1024;
        fakeFolder.remoteModifier().insert(u"A/video.mov"_s, bigSize, 'V');
        QVERIFY(fakeFolder.syncOnce());
        QCOMPARE(QFileInfo(fakeFolder.localPath() + u"A/video.mov"_s).size(), bigSize);

        fakeFolder.remoteModifier().find(u"A/video.mov"_s)->size = 1024 * 1024;
        fakeFolder.remoteModifier().setContents(u"A/video.mov"_s, 'S');
        QVERIFY(fakeFolder.syncOnce());

        // The server version is synced, and the big local version is kept in the backup folder.
        QCOMPARE(fakeFolder.currentLocalState(), fakeFolder.currentRemoteState());
        const QFileInfo kept(fakeFolder.backupPathOf(u"A/video.mov"_s));
        QVERIFY(kept.exists());
        QCOMPARE(kept.size(), bigSize);
        QVERIFY(hasAction(u"A/video.mov"_s, u"local-replace-shrunk-file"_s));
    }

    void testNormalServerUpdateKeepsNoBackup()
    {
        FakeFolder fakeFolder{FileInfo::A12_B12_C12_S12()};
        constexpr qint64 size = 4 * 1024 * 1024;
        fakeFolder.remoteModifier().insert(u"A/doc.bin"_s, size, 'D');
        QVERIFY(fakeFolder.syncOnce());

        fakeFolder.remoteModifier().find(u"A/doc.bin"_s)->size = size - 1000;
        fakeFolder.remoteModifier().setContents(u"A/doc.bin"_s, 'E');
        QVERIFY(fakeFolder.syncOnce());

        QCOMPARE(fakeFolder.currentLocalState(), fakeFolder.currentRemoteState());
        QVERIFY(!QFileInfo::exists(fakeFolder.backupPathOf(u"A/doc.bin"_s)));
        QVERIFY(!hasAction(u"A/doc.bin"_s, u"local-replace-shrunk-file"_s));
    }

    void testRemovedFolderGoesToBackupInOnePiece()
    {
        FakeFolder fakeFolder{FileInfo::A12_B12_C12_S12()};

        fakeFolder.remoteModifier().remove(u"B"_s);
        QVERIFY(fakeFolder.syncOnce());

        QVERIFY(!QFileInfo::exists(fakeFolder.localPath() + u"B"_s));
        QVERIFY(QFileInfo::exists(fakeFolder.backupPathOf(u"B/b1"_s)));
        QVERIFY(QFileInfo::exists(fakeFolder.backupPathOf(u"B/b2"_s)));
        QCOMPARE(fakeFolder.currentLocalState(), fakeFolder.currentRemoteState());
    }

    void testBackupKeepsEarlierCopies()
    {
        FakeFolder fakeFolder{FileInfo::A12_B12_C12_S12()};

        fakeFolder.remoteModifier().remove(u"A/a1"_s);
        QVERIFY(fakeFolder.syncOnce());
        fakeFolder.remoteModifier().insert(u"A/a1"_s);
        QVERIFY(fakeFolder.syncOnce());
        fakeFolder.remoteModifier().remove(u"A/a1"_s);
        QVERIFY(fakeFolder.syncOnce());

        QVERIFY(QFileInfo::exists(fakeFolder.backupPathOf(u"A/a1"_s)));
        QVERIFY(QFileInfo::exists(fakeFolder.backupPathOf(u"A/a1 (2)"_s)));
    }

    void testNewLocalFilesInRemovedFolderAreUploaded()
    {
        FakeFolder fakeFolder{FileInfo{}};
        fakeFolder.remoteModifier().mkdir(u"directory"_s);
        fakeFolder.remoteModifier().mkdir(u"directory/subdir"_s);
        fakeFolder.remoteModifier().insert(u"directory/file1"_s);
        fakeFolder.remoteModifier().insert(u"directory/subdir/fileTxt1.txt"_s);
        fakeFolder.remoteModifier().mkdir(u"directory/untouched"_s);
        fakeFolder.remoteModifier().insert(u"directory/untouched/old.txt"_s);
        QVERIFY(fakeFolder.syncOnce());

        fakeFolder.remoteModifier().remove(u"directory"_s);
        fakeFolder.localModifier().insert(u"directory/file4"_s);
        fakeFolder.localModifier().insert(u"directory/subdir/fileTxt4.txt"_s);
        QVERIFY(fakeFolder.syncOnce());

        // New local files and the folders holding them are restored on the server ...
        QVERIFY(fakeFolder.currentRemoteState().find(u"directory/file4"_s));
        QVERIFY(fakeFolder.currentRemoteState().find(u"directory/subdir/fileTxt4.txt"_s));
        // ... while what the server removed goes away locally, into the backup.
        QVERIFY(!fakeFolder.currentLocalState().find(u"directory/file1"_s));
        QVERIFY(!fakeFolder.currentLocalState().find(u"directory/subdir/fileTxt1.txt"_s));
        QVERIFY(!fakeFolder.currentLocalState().find(u"directory/untouched"_s));
        QVERIFY(QFileInfo::exists(fakeFolder.backupPathOf(u"directory/file1"_s)));
        QVERIFY(QFileInfo::exists(fakeFolder.backupPathOf(u"directory/untouched/old.txt"_s)));
        QCOMPARE(fakeFolder.currentLocalState(), fakeFolder.currentRemoteState());
    }

    void testFileChangedDuringSyncIsKept()
    {
        FakeFolder fakeFolder{FileInfo::A12_B12_C12_S12()};
        fakeFolder.remoteModifier().remove(u"A/a1"_s);
        connect(&fakeFolder.syncEngine(), &SyncEngine::aboutToPropagate, this, [&fakeFolder] {
            fakeFolder.localModifier().appendByte(u"A/a1"_s);
        });

        ItemCompletedSpy completeSpy(fakeFolder);
        fakeFolder.syncOnce();
        QVERIFY(QFileInfo::exists(fakeFolder.localPath() + u"A/a1"_s));
        QCOMPARE(completeSpy.findItem(u"A/a1"_s)->_status, SyncFileItem::Restoration);
        QVERIFY(hasActionLogEntry(u"A/a1"_s, u"kept-changed-locally"_s));

        disconnect(&fakeFolder.syncEngine(), &SyncEngine::aboutToPropagate, this, nullptr);
        QVERIFY(fakeFolder.syncOnce());
        QVERIFY(fakeFolder.currentRemoteState().find(u"A/a1"_s));
        QCOMPARE(fakeFolder.currentLocalState(), fakeFolder.currentRemoteState());
    }

    void testFileDroppedIntoFolderDuringRemovalIsKept()
    {
        FakeFolder fakeFolder{FileInfo::A12_B12_C12_S12()};
        fakeFolder.remoteModifier().remove(u"A"_s);
        connect(&fakeFolder.syncEngine(), &SyncEngine::aboutToPropagate, this, [&fakeFolder] {
            fakeFolder.localModifier().insert(u"A/dropped.pdf"_s, 128);
        });

        ItemCompletedSpy completeSpy(fakeFolder);
        fakeFolder.syncOnce();
        QVERIFY(QFileInfo::exists(fakeFolder.localPath() + u"A/dropped.pdf"_s));
        QVERIFY(!QFileInfo::exists(fakeFolder.localPath() + u"A/a1"_s));
        QVERIFY(QFileInfo::exists(fakeFolder.backupPathOf(u"A/a1"_s)));
        QCOMPARE(completeSpy.findItem(u"A"_s)->_status, SyncFileItem::Restoration);
        QVERIFY(hasActionLogEntry(u"A/dropped.pdf"_s, u"kept-not-synced"_s));

        disconnect(&fakeFolder.syncEngine(), &SyncEngine::aboutToPropagate, this, nullptr);
        QVERIFY(fakeFolder.syncOnce());
        QVERIFY(fakeFolder.currentRemoteState().find(u"A/dropped.pdf"_s));
        QVERIFY(!fakeFolder.currentRemoteState().find(u"A/a1"_s));
        QCOMPARE(fakeFolder.currentLocalState(), fakeFolder.currentRemoteState());
    }

    void testDisposableFilesDoNotKeepFolder()
    {
        FakeFolder fakeFolder{FileInfo::A12_B12_C12_S12()};
        fakeFolder.syncEngine().excludedFiles().addManualExclude(u"]Thumbs.db"_s);
        fakeFolder.localModifier().insert(u"A/Thumbs.db"_s);
        QVERIFY(fakeFolder.syncOnce());

        fakeFolder.remoteModifier().remove(u"A"_s);
        QVERIFY(fakeFolder.syncOnce());
        QVERIFY(!QFileInfo::exists(fakeFolder.localPath() + u"A"_s));
        QVERIFY(!fakeFolder.currentRemoteState().find(u"A"_s));
    }

    void testReplacedFileWithSameNameSizeAndTimeIsUploaded()
    {
        FakeFolder fakeFolder{FileInfo::A12_B12_C12_S12()};
        SyncJournalFileRecord record;
        QVERIFY(fakeFolder.syncJournal().getFileRecord(u"A/a1"_s, &record));
        QVERIFY(record.isValid());

        // A copy of the file is put back while the server removed the original. The copy exists
        // before the original goes, so it cannot get the original's inode.
        fakeFolder.remoteModifier().remove(u"A/a1"_s);
        QVERIFY(QFile::copy(fakeFolder.localPath() + u"A/a1"_s, fakeFolder.localPath() + u"A/copy"_s));
        fakeFolder.localModifier().remove(u"A/a1"_s);
        fakeFolder.localModifier().rename(u"A/copy"_s, u"A/a1"_s);
        fakeFolder.localModifier().setModTime(u"A/a1"_s, Utility::qDateTimeFromTime_t(record._modtime));
        QCOMPARE(FileSystem::getSize(fakeFolder.localPath() + u"A/a1"_s), record._fileSize);

        QVERIFY(fakeFolder.syncOnce());
        QVERIFY(QFileInfo::exists(fakeFolder.localPath() + u"A/a1"_s));
        QVERIFY(fakeFolder.currentRemoteState().find(u"A/a1"_s));
    }

    void testPlanKeepsUnknownAndChangedItems()
    {
        QTemporaryDir root;
        QDir(root.path()).mkpath(u"F/inner/deeper"_s);
        QDir(root.path()).mkpath(u"F/clean"_s);
        const auto write = [&root](const QString &path) {
            QFile file(QDir(root.path()).filePath(path));
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write("data");
        };
        write(u"F/synced"_s);
        write(u"F/clean/synced"_s);
        write(u"F/inner/deeper/new"_s);
        write(u"F/junk"_s);

        const auto recordFor = [&root](const QString &path, const bool isDirectory) {
            auto record = SyncJournalFileRecord{};
            record._path = path.toUtf8();
            record._type = isDirectory ? ItemTypeDirectory : ItemTypeFile;
            const auto absolute = QDir(root.path()).filePath(path);
            record._fileSize = isDirectory ? 0 : FileSystem::getSize(absolute);
            record._modtime = FileSystem::getModTime(absolute);
            record._etag = "etag";
            record._fileId = "id";
            return record;
        };
        // The journal as it was after the last sync; later changes on disk must not alter it.
        auto journal = QHash<QString, SyncJournalFileRecord>{};
        for (const auto &path : {u"F/synced"_s, u"F/clean/synced"_s}) {
            journal.insert(path, recordFor(path, false));
        }
        for (const auto &path : {u"F/clean"_s, u"F/inner"_s, u"F/inner/deeper"_s}) {
            journal.insert(path, recordFor(path, true));
        }
        const auto lookup = [&journal](const QString &path) -> std::optional<SyncJournalFileRecord> {
            if (const auto it = journal.constFind(path); it != journal.constEnd()) {
                return *it;
            }
            return std::nullopt;
        };
        const auto junk = [](const QString &path, bool) {
            return path == u"F/junk"_s;
        };

        auto plan = LocalDeletion::planFolderRemoval(root.path(), u"F"_s, lookup, junk);
        QCOMPARE(plan.keep, QStringList{u"F/inner/deeper/new"_s});
        QCOMPARE(plan.keptFolders, (QStringList{u"F"_s, u"F/inner"_s, u"F/inner/deeper"_s}));
        QCOMPARE(plan.removable, (QStringList{u"F/clean"_s, u"F/junk"_s, u"F/synced"_s}));
        QVERIFY(!plan.removesEverything());

        // A synced file that changed is kept as well.
        write(u"F/clean/synced"_s);
        QFile(QDir(root.path()).filePath(u"F/clean/synced"_s)).resize(1);
        plan = LocalDeletion::planFolderRemoval(root.path(), u"F"_s, lookup, junk);
        QCOMPARE(plan.keep, (QStringList{u"F/clean/synced"_s, u"F/inner/deeper/new"_s}));

        // Without anything to keep, the folder goes as a whole.
        QVERIFY(QFile::remove(QDir(root.path()).filePath(u"F/inner/deeper/new"_s)));
        QVERIFY(QFile::remove(QDir(root.path()).filePath(u"F/clean/synced"_s)));
        plan = LocalDeletion::planFolderRemoval(root.path(), u"F"_s, lookup, junk);
        QVERIFY(plan.removesEverything());
        QCOMPARE(plan.removable, QStringList{u"F"_s});
    }

    void testPreserveNeverDeletesWhenNothingCanKeepTheItem()
    {
        QTemporaryDir root;
        const auto path = QDir(root.path()).filePath(u"precious"_s);
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("data");
        file.close();

        // A file where the backup folder should be makes it impossible to create.
        const auto previousBackup = LocalDeletion::backupDirectory();
        const auto restore = qScopeGuard([&previousBackup] {
            LocalDeletion::setBackupDirectory(previousBackup);
        });
        LocalDeletion::setRecycleBinEnabled(false);
        const auto blocker = QDir(root.path()).filePath(u"blocked"_s);
        QFile blockerFile(blocker);
        QVERIFY(blockerFile.open(QIODevice::WriteOnly));
        blockerFile.close();
        LocalDeletion::setBackupDirectory(blocker);

        const auto result = LocalDeletion::preserve(path, u"Folder"_s, u"precious"_s);
        QCOMPARE(result.method, LocalDeletion::Method::Failed);
        QVERIFY(!result.error.isEmpty());
        QVERIFY(QFileInfo::exists(path));
    }

    void testMatchesRecordChecksSizeTimeAndInode()
    {
        QTemporaryDir root;
        const auto path = QDir(root.path()).filePath(u"file"_s);
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("data");
        file.close();

        auto record = SyncJournalFileRecord{};
        record._path = "file";
        record._type = ItemTypeFile;
        record._etag = "etag";
        record._fileId = "id";
        record._fileSize = FileSystem::getSize(path);
        record._modtime = FileSystem::getModTime(path);
        QVERIFY(FileSystem::getInode(path, &record._inode));
        QVERIFY(LocalDeletion::matchesRecord(path, record));

        auto otherInode = record;
        ++otherInode._inode;
        QVERIFY(!LocalDeletion::matchesRecord(path, otherInode));

        auto otherSize = record;
        ++otherSize._fileSize;
        QVERIFY(!LocalDeletion::matchesRecord(path, otherSize));

        auto otherTime = record;
        ++otherTime._modtime;
        QVERIFY(!LocalDeletion::matchesRecord(path, otherTime));

        QVERIFY(!LocalDeletion::matchesRecord(path, SyncJournalFileRecord{}));
    }
    void testFileLostOnServerIsKeptAndUploadedAgain()
    {
        FakeFolder fakeFolder{FileInfo::A12_B12_C12_S12()};
        serveTrashBin(fakeFolder, {});

        // Gone from the server, but nobody deleted it: it is not in the trash bin.
        fakeFolder.remoteModifier().remove(u"A/a1"_s);
        QVERIFY(fakeFolder.syncOnce());
        QVERIFY(QFileInfo::exists(fakeFolder.localPath() + u"A/a1"_s));
        QVERIFY(hasAction(u"A/a1"_s, u"server-loss-kept"_s));

        QVERIFY(fakeFolder.syncOnce());
        QVERIFY(fakeFolder.currentRemoteState().find(u"A/a1"_s));
        QCOMPARE(fakeFolder.currentLocalState(), fakeFolder.currentRemoteState());
    }

    void testFolderLostOnServerIsKeptAndUploadedAgain()
    {
        FakeFolder fakeFolder{FileInfo::A12_B12_C12_S12()};
        serveTrashBin(fakeFolder, {});

        fakeFolder.remoteModifier().remove(u"A"_s);
        QVERIFY(fakeFolder.syncOnce());
        QVERIFY(QFileInfo::exists(fakeFolder.localPath() + u"A/a1"_s));
        QVERIFY(QFileInfo::exists(fakeFolder.localPath() + u"A/a2"_s));
        QVERIFY(hasAction(u"A"_s, u"server-loss-kept"_s));

        QVERIFY(fakeFolder.syncOnce());
        QVERIFY(fakeFolder.currentRemoteState().find(u"A/a1"_s));
        QVERIFY(fakeFolder.currentRemoteState().find(u"A/a2"_s));
        QCOMPARE(fakeFolder.currentLocalState(), fakeFolder.currentRemoteState());
    }

    void testFileDeletedByPersonIsMirrored()
    {
        FakeFolder fakeFolder{FileInfo::A12_B12_C12_S12()};
        const auto fileId = fakeFolder.remoteModifier().find(u"A/a1"_s)->fileId;
        serveTrashBin(fakeFolder, {{u"A/a1"_s, numericId(fileId)}});

        fakeFolder.remoteModifier().remove(u"A/a1"_s);
        QVERIFY(fakeFolder.syncOnce());
        QVERIFY(!QFileInfo::exists(fakeFolder.localPath() + u"A/a1"_s));
        QVERIFY(QFileInfo::exists(fakeFolder.backupPathOf(u"A/a1"_s)));
        QVERIFY(hasAction(u"A/a1"_s, u"server-delete-confirmed"_s));
        QCOMPARE(fakeFolder.currentLocalState(), fakeFolder.currentRemoteState());
    }

    void testFolderDeletedByPersonIsMirrored()
    {
        FakeFolder fakeFolder{FileInfo::A12_B12_C12_S12()};
        const auto fileId = fakeFolder.remoteModifier().find(u"A"_s)->fileId;
        serveTrashBin(fakeFolder, {{u"A"_s, numericId(fileId)}});

        fakeFolder.remoteModifier().remove(u"A"_s);
        QVERIFY(fakeFolder.syncOnce());
        QVERIFY(!QFileInfo::exists(fakeFolder.localPath() + u"A"_s));
        QVERIFY(QFileInfo::exists(fakeFolder.backupPathOf(u"A/a1"_s)));
        QVERIFY(hasAction(u"A"_s, u"server-delete-confirmed"_s));
        QCOMPARE(fakeFolder.currentLocalState(), fakeFolder.currentRemoteState());
    }

    void testUnreadableTrashBinStillMirrorsToBackup()
    {
        // The fake server has no trash bin, like a server without the trash bin app.
        FakeFolder fakeFolder{FileInfo::A12_B12_C12_S12()};
        fakeFolder.remoteModifier().remove(u"A/a1"_s);
        QVERIFY(fakeFolder.syncOnce());
        QVERIFY(!QFileInfo::exists(fakeFolder.localPath() + u"A/a1"_s));
        QVERIFY(QFileInfo::exists(fakeFolder.backupPathOf(u"A/a1"_s)));
        QVERIFY(hasAction(u"A/a1"_s, u"server-delete-unverified"_s));
    }

    void testJudgeMatchesFileIdThenLocation()
    {
        const auto trash = QList<DeletionVerifier::TrashEntry>{
            {u"Docs/report.pdf"_s, "123", u"admin"_s, 1},
            {u"Docs/old.txt"_s, {}, u"admin"_s, 2},
        };
        // The same file id, even after a move on the server.
        QCOMPARE(DeletionVerifier::judge({u"elsewhere.pdf"_s, "00000123ocabc"}, u"/Docs/"_s, trash).verdict, DeletionVerifier::Verdict::DeletedByPerson);
        // A new file at a path that an earlier, different file was deleted from: not that deletion.
        QCOMPARE(DeletionVerifier::judge({u"report.pdf"_s, "00000999ocabc"}, u"/Docs/"_s, trash).verdict, DeletionVerifier::Verdict::Lost);
        // Without a file id, the original location decides.
        QCOMPARE(DeletionVerifier::judge({u"old.txt"_s, "00000777ocabc"}, u"/Docs/"_s, trash).verdict, DeletionVerifier::Verdict::DeletedByPerson);
        QCOMPARE(DeletionVerifier::judge({u"Docs/old.txt"_s, {}}, u"/"_s, trash).verdict, DeletionVerifier::Verdict::DeletedByPerson);
        QCOMPARE(DeletionVerifier::judge({u"missing.txt"_s, "5"}, u"/"_s, trash).verdict, DeletionVerifier::Verdict::Lost);
    }

    void testNumericFileId()
    {
        QCOMPARE(DeletionVerifier::numericFileId("00000123ocabc"), QByteArray("123"));
        QCOMPARE(DeletionVerifier::numericFileId("123"), QByteArray("123"));
        QCOMPARE(DeletionVerifier::numericFileId("0"), QByteArray("0"));
        QCOMPARE(DeletionVerifier::numericFileId("ocabc"), QByteArray());
    }

    void testTrashEntryFromProperties()
    {
        auto entry = DeletionVerifier::TrashEntry{};
        QVERIFY(!DeletionVerifier::trashEntryFromProperties({{u"resourcetype"_s, u"collection"_s}}, &entry));
        QVERIFY(DeletionVerifier::trashEntryFromProperties({{u"trashbin-original-location"_s, u"A/a1"_s},
                                                            {u"fileid"_s, u"42"_s},
                                                            {u"trashbin-deleted-by-id"_s, u"martin"_s},
                                                            {u"trashbin-deletion-time"_s, u"1765000000"_s}},
                                                           &entry));
        QCOMPARE(entry.originalLocation, u"A/a1"_s);
        QCOMPARE(entry.fileId, QByteArray("42"));
        QCOMPARE(entry.deletedBy, u"martin"_s);
        QCOMPARE(entry.deletionTime, qint64{1765000000});
    }
};

QTEST_GUILESS_MAIN(TestSyncSafety)
#include "testsyncsafety.moc"
