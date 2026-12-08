/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "syncenginetestutils.h"

#include "configfile.h"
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

    void testDeletionPromptIsOnByDefault()
    {
        QTemporaryDir configDir;
        const auto previousConfigDir = ConfigFile().configPath();
        const auto restore = qScopeGuard([&previousConfigDir] {
            ConfigFile::setConfDir(previousConfigDir);
        });
        QVERIFY(ConfigFile::setConfDir(configDir.path()));
        QVERIFY(ConfigFile().promptDeleteFiles());
        QCOMPARE(ConfigFile().deleteFilesThreshold(), 10);
    }

    void testManyRemovalsAskFirst()
    {
        FakeFolder fakeFolder{FileInfo{}};
        for (auto i = 0; i < 11; ++i) {
            fakeFolder.remoteModifier().insert(u"file%1"_s.arg(i));
        }
        fakeFolder.remoteModifier().insert(u"stays"_s);
        QVERIFY(fakeFolder.syncOnce());
        ConfigFile().setPromptDeleteFiles(true);

        auto asked = 0;
        connect(&fakeFolder.syncEngine(),
                &SyncEngine::aboutToRemoveAllFiles,
                this,
                [&](SyncFileItem::Direction direction, const std::function<void(bool)> &callback) {
                    ++asked;
                    QCOMPARE(direction, SyncFileItem::Down);
                    QCOMPARE(fakeFolder.syncEngine().itemsToRemove().size(), 11);
                    callback(true);
                });
        for (auto i = 0; i < 11; ++i) {
            fakeFolder.remoteModifier().remove(u"file%1"_s.arg(i));
        }
        QVERIFY(!fakeFolder.syncOnce());
        QCOMPARE(asked, 1);
        QVERIFY(QFileInfo::exists(fakeFolder.localPath() + u"file0"_s));

        const auto entries = actionLogEntries();
        QVERIFY(std::ranges::any_of(entries, [](const QJsonObject &entry) {
            return entry.value(u"action"_s).toString() == u"deletion-confirmation-answered"_s && entry.value(u"answer"_s).toString() == u"keep"_s;
        }));
        ConfigFile().setPromptDeleteFiles(false);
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
        const auto lookup = [&](const QString &path) -> std::optional<SyncJournalFileRecord> {
            if (path == u"F/synced"_s || path == u"F/clean/synced"_s) {
                return recordFor(path, false);
            }
            if (path == u"F/clean"_s || path == u"F/inner"_s || path == u"F/inner/deeper"_s) {
                return recordFor(path, true);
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
};

QTEST_GUILESS_MAIN(TestSyncSafety)
#include "testsyncsafety.moc"
