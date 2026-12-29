/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "modern/tray/transferlistmodel.h"
#include "progressdispatcher.h"
#include "systray.h"
#include "theme.h"
#include "tray/usermodel.h"

#include <QAbstractItemModelTester>
#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QQuickItem>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTest>

#include "foldermantestutils.h"
#include "modern/tray/traypopupcontroller.h"

using namespace Qt::StringLiterals;
using OCC::Modern::TransferListModel;
using Stage = OCC::UploadProgress::Stage;
using Transfer = TransferListModel::Transfer;

namespace
{
constexpr auto gigabyte = qint64{1024 * 1024 * 1024};
constexpr auto startMsecs = qint64{1'000'000};

Transfer upload(const QString &name, const qint64 size, const qint64 completed, const OCC::UploadProgress &progress = {})
{
    return {.id = name, .fileName = name, .isUpload = true, .size = size, .completed = completed, .uploadProgress = progress};
}

QString text(const TransferListModel &model, const int row, const TransferListModel::Role role)
{
    return model.data(model.index(row), role).toString();
}
}

class TestModernTransferListModel : public QObject
{
    Q_OBJECT

    std::unique_ptr<FolderManTestHelper> _folderManHelper;

private Q_SLOTS:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        QLocale::setDefault(QLocale::c());
        Q_INIT_RESOURCE(resources);
        Q_INIT_RESOURCE(theme);
        _folderManHelper = std::make_unique<FolderManTestHelper>();
    }

    void describesEachStep_data()
    {
        QTest::addColumn<Transfer>("transfer");
        QTest::addColumn<QString>("completedStep");
        QTest::addColumn<QString>("status");
        QTest::addColumn<QString>("detail");
        QTest::addColumn<bool>("waiting");

        QTest::newRow("preparing") << upload(u"a"_s, 4 * gigabyte, 0, {.stage = Stage::Preparing}) << QString() << u"Preparing to upload"_s
                                   << u"Reading the file on this computer (4 GB)"_s << false;
        QTest::newRow("sending a piece") << upload(u"a"_s, 4 * gigabyte, gigabyte, {.stage = Stage::SendingPieces, .currentPiece = 12, .pieceCount = 46})
                                         << QString() << u"Uploading piece 12 of about 46"_s << u"1 GB of 4 GB"_s << false;
        QTest::newRow("sending the last piece") << upload(u"a"_s,
                                                          4 * gigabyte,
                                                          3 * gigabyte,
                                                          {.stage = Stage::SendingPieces, .currentPiece = 46, .pieceCount = 46})
                                                << QString() << u"Uploading the last piece (46)"_s << u"3 GB of 4 GB"_s << false;
        QTest::newRow("sending the only piece") << upload(u"a"_s, 4 * gigabyte, gigabyte, {.stage = Stage::SendingPieces, .currentPiece = 1, .pieceCount = 1})
                                                << QString() << u"Uploading"_s << u"1 GB of 4 GB"_s << false;
        QTest::newRow("server joining") << upload(
            u"a"_s,
            4 * gigabyte,
            4 * gigabyte,
            {.stage = Stage::ServerJoining, .currentPiece = 46, .pieceCount = 46, .waitingSinceMsecs = startMsecs - 130'000})
                                        << u"All 46 pieces uploaded (4 GB)"_s << u"Your server is putting the file together"_s
                                        << u"Waiting for 2 minute(s) 10 second(s)"_s << true;
        QTest::newRow("checking after a timeout") << upload(u"a"_s,
                                                            4 * gigabyte,
                                                            4 * gigabyte,
                                                            {.stage = Stage::CheckingServer,
                                                             .proxyStatusCode = 524,
                                                             .currentPiece = 46,
                                                             .pieceCount = 46,
                                                             .serverCheck = 4,
                                                             .waitingSinceMsecs = startMsecs - 180'000})
                                                  << u"All 46 pieces uploaded (4 GB)"_s << u"Checking if your server has finished the file"_s
                                                  << u"Waiting for 3 minute(s) · check 4 of 20"_s << true;
        QTest::newRow("single request, sent") << upload(u"a"_s, gigabyte, gigabyte) << u"All data uploaded (1 GB)"_s
                                              << u"Waiting for your server to confirm the file"_s << QString() << true;
        QTest::newRow("download")
            << Transfer{.id = u"a"_s, .fileName = u"a"_s, .size = 4 * gigabyte, .completed = gigabyte, .bytesPerSecond = 1024 * 1024, .remainingMsecs = 60'000}
            << QString() << u"Downloading"_s << u"1 GB of 4 GB · 1 MB/s · 1 minute(s) left"_s << false;
        QTest::newRow("clock set back") << upload(u"a"_s,
                                                  gigabyte,
                                                  gigabyte,
                                                  {.stage = Stage::ServerJoining, .pieceCount = 2, .waitingSinceMsecs = startMsecs + 60'000})
                                        << u"All 2 pieces uploaded (1 GB)"_s << u"Your server is putting the file together"_s << QString() << true;
    }

    void describesEachStep()
    {
        QFETCH(Transfer, transfer);
        QFETCH(QString, completedStep);
        QFETCH(QString, status);
        QFETCH(QString, detail);
        QFETCH(bool, waiting);

        TransferListModel model;
        model.update({transfer}, startMsecs);
        QCOMPARE(model.count(), 1);
        QCOMPARE(text(model, 0, TransferListModel::CompletedStepRole), completedStep);
        QCOMPARE(text(model, 0, TransferListModel::StatusRole), status);
        QCOMPARE(text(model, 0, TransferListModel::DetailRole), detail);
        QCOMPARE(model.data(model.index(0), TransferListModel::WaitingRole).toBool(), waiting);
        QCOMPARE(model.waitingForServer(), waiting);
    }

    void explainsTheTimeout()
    {
        TransferListModel model;
        model.update({upload(u"a"_s, gigabyte, gigabyte, {.stage = Stage::CheckingServer, .proxyStatusCode = 524, .pieceCount = 9, .serverCheck = 1})},
                     startMsecs);
        const auto note = text(model, 0, TransferListModel::NoteRole);
        QVERIFY2(note.contains("error 524"_L1), qPrintable(note));
        QVERIFY2(note.contains("every 15 seconds"_L1), qPrintable(note));
    }

    void listsWaitingFilesFirstAndCountsTheRest()
    {
        TransferListModel model;
        QAbstractItemModelTester tester(&model);
        const auto waiting = upload(u"waiting"_s, 10, 10, {.stage = Stage::ServerJoining, .pieceCount = 2});
        model.update({upload(u"small"_s, 100, 1), upload(u"large"_s, 1000, 1), waiting, upload(u"medium"_s, 500, 1)}, startMsecs);

        QCOMPARE(model.count(), 2);
        QCOMPARE(text(model, 0, TransferListModel::FileNameRole), u"waiting"_s);
        QCOMPARE(text(model, 1, TransferListModel::FileNameRole), u"large"_s);
        QCOMPARE(model.hiddenCount(), 2);
        QVERIFY(!model.waitingForServer());

        QSignalSpy resetSpy(&model, &QAbstractItemModel::modelReset);
        QSignalSpy dataSpy(&model, &QAbstractItemModel::dataChanged);
        model.update({waiting, upload(u"large"_s, 1000, 500)}, startMsecs);
        QCOMPARE(resetSpy.count(), 0);
        QCOMPARE(dataSpy.count(), 1);
        QCOMPARE(model.data(model.index(1), TransferListModel::ProgressRole).toDouble(), 0.5);
        QCOMPARE(model.hiddenCount(), 0);

        model.update({}, startMsecs);
        QCOMPARE(model.count(), 0);
        QVERIFY(!model.waitingForServer());
    }

    void hidesFilesThatFlashBy()
    {
        TransferListModel model;
        model.update({upload(u"first"_s, 100, 1)}, startMsecs);
        QCOMPARE(model.count(), 1);

        model.update({upload(u"second"_s, 100, 1)}, startMsecs);
        QCOMPARE(model.count(), 0);
        model.update({upload(u"second"_s, 100, 50)}, startMsecs);
        QCOMPARE(model.count(), 1);

        model.clear();
        model.update({upload(u"third"_s, 100, 1)}, startMsecs);
        QCOMPARE(model.count(), 1);
    }

    void readsOnlyFileTransfersFromTheProgress()
    {
        OCC::ProgressInfo progress;
        OCC::SyncFileItem file;
        file._file = u"Videos/film.mp4"_s;
        file._type = ItemTypeFile;
        file._direction = OCC::SyncFileItem::Up;
        file._instruction = CSYNC_INSTRUCTION_NEW;
        file._size = gigabyte;
        file._uploadProgress = {.stage = Stage::ServerJoining, .currentPiece = 3, .pieceCount = 3};
        progress.adjustTotalsForFile(file);
        progress.setProgressItem(file, gigabyte);

        auto deletion = file;
        deletion._file = u"old.txt"_s;
        deletion._instruction = CSYNC_INSTRUCTION_REMOVE;
        progress.adjustTotalsForFile(deletion);
        progress.setProgressItem(deletion, 0);

        const auto transfers = TransferListModel::transfersOf(u"1"_s, progress);
        QCOMPARE(transfers.size(), 1);
        QCOMPARE(transfers.constFirst().fileName, u"film.mp4"_s);
        QCOMPARE(transfers.constFirst().completed, gigabyte);
        QVERIFY(transfers.constFirst().isUpload);
        QVERIFY(transfers.constFirst().isWaitingForServer());

        progress.setProgressComplete(file);
        QVERIFY(TransferListModel::transfersOf(u"1"_s, progress).isEmpty());
    }

    void cardShowsTheRows()
    {
        qmlRegisterSingletonInstance("com.nextcloud.desktopclient", 1, 0, "UserModel", OCC::UserModel::instance());
        qmlRegisterSingletonInstance("com.nextcloud.desktopclient", 1, 0, "Theme", OCC::Theme::instance());
        OCC::Systray::instance()->createTrayEngine();
        const auto engine = OCC::Systray::instance()->trayEngine();
        OCC::Modern::TrayPopupController::prepareQmlEngine(engine);

        TransferListModel model;
        const auto joining = OCC::UploadProgress{.stage = Stage::ServerJoining, .pieceCount = 46};
        model.update({upload(u"a.mp4"_s, 300, 300, joining), upload(u"b.mp4"_s, 200, 200, joining), upload(u"c.mp4"_s, 100, 1)}, startMsecs);

        QQmlComponent component(engine, QUrl(u"qrc:/qml/src/gui/modern/qml/TransferList.qml"_s));
        const auto card = std::unique_ptr<QObject>(component.createWithInitialProperties({
            {u"transfers"_s, QVariant::fromValue(&model)},
            {u"width"_s, 360},
        }));
        QVERIFY2(card, qPrintable(component.errorString()));

        const auto repeater = card->findChild<QQuickItem *>(u"modernTransferRepeater"_s);
        QVERIFY(repeater);
        QCOMPARE(repeater->property("count").toInt(), 2);

        for (const auto row : {0, 1}) {
            QQuickItem *item = nullptr;
            QVERIFY(QMetaObject::invokeMethod(repeater, "itemAt", Q_RETURN_ARG(QQuickItem *, item), Q_ARG(int, row)));
            QVERIFY(item);
            QCOMPARE(item->findChild<QObject *>(u"modernTransferStatus"_s)->property("text").toString(), u"Your server is putting the file together"_s);
            // The advice appears once.
            QCOMPARE(item->findChild<QObject *>(u"modernTransferNote"_s)->property("visible").toBool(), row == 0);
        }
        QVERIFY(card->findChild<QObject *>(u"modernTransferHiddenCount"_s)->property("text").toString().endsWith("1"_L1));
    }
};

QTEST_MAIN(TestModernTransferListModel)
#include "testmoderntransferlistmodel.moc"
