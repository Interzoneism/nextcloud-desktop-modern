/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include <QtTest>

#include "modern/diagnostics/structuredlogsink.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>

using namespace Qt::StringLiterals;
using OCC::Modern::StructuredLogSink;

namespace
{

QList<QJsonObject> readRecords(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    auto records = QList<QJsonObject>{};
    while (!file.atEnd()) {
        records.append(QJsonDocument::fromJson(file.readLine()).object());
    }
    return records;
}

StructuredLogSink::Record makeRecord(const QtMsgType type, const QString &message)
{
    auto record = StructuredLogSink::Record{};
    record.timestamp = QDateTime(QDate(2026, 12, 6), QTime(13, 43, 18, 123), QTimeZone::UTC);
    record.type = type;
    record.category = u"nextcloud.sync.propagator"_s;
    record.message = message;
    record.file = u"src/libsync/propagateupload.cpp"_s;
    record.line = 42;
    record.function = u"void OCC::PropagateUpload::start()"_s;
    record.threadId = 0xabc;
    record.sessionId = u"20261206-134318-4242"_s;
    return record;
}

}

class TestModernStructuredLogSink : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void testFormatRecordContainsAllFields()
    {
        const auto json = StructuredLogSink::formatRecord(makeRecord(QtWarningMsg, u"Upload failed"_s));
        QVERIFY(json.endsWith('\n'));
        QCOMPARE(json.count('\n'), 1);

        const auto object = QJsonDocument::fromJson(json).object();
        QCOMPARE(object.value(u"ts"_s).toString(), u"2026-12-06T13:43:18.123Z"_s);
        QCOMPARE(object.value(u"lvl"_s).toString(), u"warning"_s);
        QCOMPARE(object.value(u"cat"_s).toString(), u"nextcloud.sync.propagator"_s);
        QCOMPARE(object.value(u"msg"_s).toString(), u"Upload failed"_s);
        QCOMPARE(object.value(u"file"_s).toString(), u"src/libsync/propagateupload.cpp"_s);
        QCOMPARE(object.value(u"line"_s).toInt(), 42);
        QCOMPARE(object.value(u"fn"_s).toString(), u"void OCC::PropagateUpload::start()"_s);
        QCOMPARE(object.value(u"thr"_s).toString(), u"abc"_s);
        QCOMPARE(object.value(u"session"_s).toString(), u"20261206-134318-4242"_s);
    }

    void testFormatRecordOmitsMissingSourceLocation()
    {
        auto record = makeRecord(QtInfoMsg, u"multi\nline \"quoted\""_s);
        record.file.clear();
        record.function.clear();
        const auto json = StructuredLogSink::formatRecord(record);
        QCOMPARE(json.count('\n'), 1);

        const auto object = QJsonDocument::fromJson(json).object();
        QVERIFY(!object.contains(u"file"_s));
        QVERIFY(!object.contains(u"line"_s));
        QVERIFY(!object.contains(u"fn"_s));
        QCOMPARE(object.value(u"msg"_s).toString(), u"multi\nline \"quoted\""_s);
    }

    void testRedactSecrets_data()
    {
        QTest::addColumn<QString>("input");
        QTest::addColumn<QString>("expected");

        QTest::newRow("bearer header") << u"Authorization: Bearer abc.def-123"_s << u"Authorization: Bearer <redacted>"_s;
        QTest::newRow("basic header lowercase") << u"authorization: basic dXNlcjpwYXNz, next"_s << u"authorization: basic <redacted>, next"_s;
        QTest::newRow("query password") << u"url?user=bob&password=hunter2&x=1"_s << u"url?user=bob&password=<redacted>&x=1"_s;
        QTest::newRow("json token") << u"{\"token\": \"s3cr3t\"}"_s << u"{\"token\": \"<redacted>\"}"_s;
        QTest::newRow("app password") << u"using abcde-fghij-klmno-pqrst-uvwxy now"_s << u"using <redacted> now"_s;
        QTest::newRow("login flow app password") << u"pw "_s + QString(72, u'a') << u"pw <redacted>"_s;
        QTest::newRow("sha256 checksum kept") << u"SHA256:"_s + QString(64, u'f') << u"SHA256:"_s + QString(64, u'f');
        QTest::newRow("plain text kept") << u"Uploaded Documents/report.pdf"_s << u"Uploaded Documents/report.pdf"_s;
        QTest::newRow("empty") << QString{} << QString{};
    }

    void testRedactSecrets()
    {
        QFETCH(QString, input);
        QFETCH(QString, expected);
        QCOMPARE(StructuredLogSink::redactSecrets(input), expected);
    }

    void testSeverityOrdersLevels()
    {
        QVERIFY(StructuredLogSink::severity(QtDebugMsg) < StructuredLogSink::severity(QtInfoMsg));
        QVERIFY(StructuredLogSink::severity(QtInfoMsg) < StructuredLogSink::severity(QtWarningMsg));
        QVERIFY(StructuredLogSink::severity(QtWarningMsg) < StructuredLogSink::severity(QtCriticalMsg));
        QVERIFY(StructuredLogSink::severity(QtCriticalMsg) < StructuredLogSink::severity(QtFatalMsg));
    }

    void testWritesSessionRecordThenFilteredMessages()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        StructuredLogSink sink({.directory = dir.path(), .sessionId = u"s1"_s});

        const auto context = QMessageLogContext("file.cpp", 7, "fn()", "nextcloud.test");
        sink.write(QtDebugMsg, context, u"dropped debug"_s);
        sink.write(QtInfoMsg, context, u"kept info"_s);
        sink.write(QtCriticalMsg, context, u"password=hunter2"_s);
        sink.flush();

        QCOMPARE(QFileInfo(sink.currentFilePath()).fileName(), u"structured-s1.jsonl"_s);
        const auto records = readRecords(sink.currentFilePath());
        QCOMPARE(records.size(), 3);
        QCOMPARE(records.at(0).value(u"cat"_s).toString(), u"nextcloud.modern.session"_s);
        QVERIFY(!records.at(0).value(u"version"_s).toString().isEmpty());
        QCOMPARE(records.at(1).value(u"msg"_s).toString(), u"kept info"_s);
        QCOMPARE(records.at(1).value(u"cat"_s).toString(), u"nextcloud.test"_s);
        QCOMPARE(records.at(2).value(u"lvl"_s).toString(), u"critical"_s);
        QCOMPARE(records.at(2).value(u"msg"_s).toString(), u"password=<redacted>"_s);
    }

    void testRollsOverWhenFileIsFull()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        StructuredLogSink sink({.directory = dir.path(), .sessionId = u"s2"_s, .maxFileBytes = 2048});

        const auto context = QMessageLogContext("file.cpp", 1, "fn()", "nextcloud.test");
        for (auto i = 0; i < 40; ++i) {
            sink.write(QtWarningMsg, context, u"message number %1 with some padding text"_s.arg(i));
        }
        sink.flush();

        const auto files = QDir(dir.path()).entryList({u"structured-s2*.jsonl"_s}, QDir::Files, QDir::Name);
        QVERIFY(files.size() > 1);
        QVERIFY(files.contains(u"structured-s2.jsonl"_s));
        QVERIFY(files.contains(u"structured-s2-1.jsonl"_s));
        for (const auto &file : files) {
            const auto records = readRecords(dir.filePath(file));
            QVERIFY(!records.isEmpty());
            QCOMPARE(records.constFirst().value(u"cat"_s).toString(), u"nextcloud.modern.session"_s);
            QVERIFY(QFileInfo(dir.filePath(file)).size() <= 2048);
        }
    }

    void testRemovesOldestFilesBeyondLimit()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        for (auto i = 0; i < 5; ++i) {
            QFile old(dir.filePath(u"structured-old%1.jsonl"_s.arg(i)));
            QVERIFY(old.open(QIODevice::WriteOnly));
            old.close();
            const auto modified = QDateTime::currentDateTimeUtc().addDays(-10 + i);
            QVERIFY(old.open(QIODevice::ReadWrite));
            QVERIFY(old.setFileTime(modified, QFileDevice::FileModificationTime));
            old.close();
        }
        QFile unrelated(dir.filePath(u"nextcloud.log"_s));
        QVERIFY(unrelated.open(QIODevice::WriteOnly));
        unrelated.close();

        StructuredLogSink sink({.directory = dir.path(), .sessionId = u"new"_s, .maxFiles = 3});

        const auto files = QDir(dir.path()).entryList({u"structured-*.jsonl"_s}, QDir::Files, QDir::Name);
        QCOMPARE(files, QStringList({u"structured-new.jsonl"_s, u"structured-old3.jsonl"_s, u"structured-old4.jsonl"_s}));
        QVERIFY(QFile::exists(dir.filePath(u"nextcloud.log"_s)));
    }

    void testInstallChainsPreviousHandler()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());

        static auto previousHandlerCalls = 0;
        const auto original = qInstallMessageHandler([](QtMsgType, const QMessageLogContext &, const QString &) {
            ++previousHandlerCalls;
        });

        {
            const auto sink = std::unique_ptr<StructuredLogSink>(StructuredLogSink::install({.directory = dir.path(), .sessionId = u"chain"_s}));
            QCOMPARE(StructuredLogSink::instance(), sink.get());
            qInfo("chained message");
            sink->flush();

            QCOMPARE(previousHandlerCalls, 1);
            const auto records = readRecords(sink->currentFilePath());
            QCOMPARE(records.size(), 2);
            QCOMPARE(records.at(1).value(u"msg"_s).toString(), u"chained message"_s);
        }

        QCOMPARE(StructuredLogSink::instance(), nullptr);
        qInfo("after uninstall");
        QCOMPARE(previousHandlerCalls, 2);
        qInstallMessageHandler(original);
    }
};

QTEST_GUILESS_MAIN(TestModernStructuredLogSink)
#include "testmodernstructuredlogsink.moc"
