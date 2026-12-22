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
        QVERIFY(!object.contains(u"fn"_s));
        QCOMPARE(object.value(u"thr"_s).toString(), u"abc"_s);
        QCOMPARE(object.value(u"session"_s).toString(), u"20261206-134318-4242"_s);
    }

    void testFormatRecordOmitsMissingSourceLocation()
    {
        auto record = makeRecord(QtInfoMsg, u"multi\nline \"quoted\""_s);
        record.file.clear();
        const auto json = StructuredLogSink::formatRecord(record);
        QCOMPARE(json.count('\n'), 1);

        const auto object = QJsonDocument::fromJson(json).object();
        QVERIFY(!object.contains(u"file"_s));
        QVERIFY(!object.contains(u"line"_s));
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
        StructuredLogSink sink({.directory = dir.path(), .sessionId = u"s1"_s, .infoCategories = {u"nextcloud.test"_s}});

        const auto context = QMessageLogContext("file.cpp", 7, "fn()", "nextcloud.test");
        const auto noisyContext = QMessageLogContext("file.cpp", 8, "fn()", "nextcloud.sync.discovery");
        sink.write(QtDebugMsg, context, u"dropped debug"_s);
        sink.write(QtInfoMsg, noisyContext, u"dropped info of a noisy category"_s);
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
        StructuredLogSink sink({.directory = dir.path(), .sessionId = u"s2"_s, .maxFileBytes = 2048, .maxRepeatsPerWindow = 1000});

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

    void testSourceRelativePath_data()
    {
        QTest::addColumn<QString>("input");
        QTest::addColumn<QString>("expected");

        QTest::newRow("windows build path") << u"D:\\a\\repo\\repo\\src\\libsync\\discovery.cpp"_s << u"src/libsync/discovery.cpp"_s;
        QTest::newRow("unix build path") << u"/home/me/desktop/src/gui/folder.cpp"_s << u"src/gui/folder.cpp"_s;
        QTest::newRow("nested src keeps first") << u"/b/src/3rdparty/x/src/y.cpp"_s << u"src/3rdparty/x/src/y.cpp"_s;
        QTest::newRow("test path") << u"C:/repo/test/modern/t.cpp"_s << u"test/modern/t.cpp"_s;
        QTest::newRow("unrelated path") << u"qt/qobject.cpp"_s << u"qt/qobject.cpp"_s;
        QTest::newRow("empty") << QString{} << QString{};
    }

    void testSourceRelativePath()
    {
        QFETCH(QString, input);
        QFETCH(QString, expected);
        QCOMPARE(StructuredLogSink::sourceRelativePath(input), expected);
    }

    void testInfoCategoriesMatchWholeSegments()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        StructuredLogSink sink({.directory = dir.path(), .sessionId = u"cat"_s, .infoCategories = {u"nextcloud.gui.application"_s}});

        sink.write(QtInfoMsg, QMessageLogContext("a.cpp", 1, "", "nextcloud.gui.application"), u"exact"_s);
        sink.write(QtInfoMsg, QMessageLogContext("a.cpp", 2, "", "nextcloud.gui.application.child"), u"child"_s);
        sink.write(QtInfoMsg, QMessageLogContext("a.cpp", 3, "", "nextcloud.gui.applicationother"), u"other"_s);
        sink.write(QtWarningMsg, QMessageLogContext("a.cpp", 4, "", "nextcloud.sync.discovery"), u"warning"_s);
        sink.flush();

        auto messages = QStringList{};
        const auto records = readRecords(sink.currentFilePath());
        for (const auto &record : records.mid(1)) {
            messages.append(record.value(u"msg"_s).toString());
        }
        QCOMPARE(messages, QStringList({u"exact"_s, u"child"_s, u"warning"_s}));
    }

    void testDefaultInfoCategoriesExcludeSyncDiscovery()
    {
        const auto categories = StructuredLogSink::defaultInfoCategories();
        QVERIFY(categories.contains(u"nextcloud.gui.application"_s));
        QVERIFY(categories.contains(u"nextcloud.sync.safety"_s));
        for (const auto &category : categories) {
            QVERIFY(!u"nextcloud.sync.discovery"_s.startsWith(category));
        }
    }

    void testRepeatedMessagesAreCollapsed()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        StructuredLogSink sink({.directory = dir.path(), .sessionId = u"rep"_s, .maxRepeatsPerWindow = 3, .repeatWindowMs = 60 * 1000});

        auto record = makeRecord(QtWarningMsg, QString{});
        const auto start = record.timestamp;
        for (auto i = 0; i < 10; ++i) {
            record.message = u"repeat %1"_s.arg(i);
            record.timestamp = start.addSecs(i);
            sink.write(record);
        }
        auto other = makeRecord(QtWarningMsg, u"other location"_s);
        other.line = 43;
        sink.write(other);

        record.message = u"after window"_s;
        record.timestamp = start.addSecs(61);
        sink.write(record);
        sink.flush();

        auto messages = QStringList{};
        const auto records = readRecords(sink.currentFilePath());
        for (const auto &line : records.mid(1)) {
            messages.append(line.value(u"msg"_s).toString());
        }
        QCOMPARE(messages.size(), 6);
        QCOMPARE(messages.mid(0, 3), QStringList({u"repeat 0"_s, u"repeat 1"_s, u"repeat 2"_s}));
        QCOMPARE(messages.at(3), u"other location"_s);
        QCOMPARE(messages.at(4), u"[7 similar messages from this location suppressed within 60 s; last one follows] repeat 9"_s);
        QCOMPARE(messages.at(5), u"after window"_s);
    }

    void testSessionSizeLimitKeepsOnlyCriticalMessages()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        StructuredLogSink sink({.directory = dir.path(), .sessionId = u"cap"_s, .maxSessionBytes = 3000});

        for (auto i = 0; i < 200; ++i) {
            auto record = makeRecord(QtWarningMsg, u"distinct warning %1"_s.arg(i));
            record.line = i;
            sink.write(record);
        }
        const auto bytesAtLimit = sink.sessionBytes();
        QVERIFY(bytesAtLimit <= 3000 + 1024);

        sink.write(makeRecord(QtWarningMsg, u"dropped warning"_s));
        QCOMPARE(sink.sessionBytes(), bytesAtLimit);
        sink.write(makeRecord(QtCriticalMsg, u"kept critical"_s));
        QVERIFY(sink.sessionBytes() > bytesAtLimit);
        sink.flush();

        const auto records = readRecords(sink.currentFilePath());
        auto limitNotices = 0;
        for (const auto &record : records) {
            if (record.value(u"msg"_s).toString().startsWith(u"Session log reached its limit"_s)) {
                ++limitNotices;
            }
            QVERIFY(record.value(u"msg"_s).toString() != u"dropped warning"_s);
        }
        QCOMPARE(limitNotices, 1);
        QCOMPARE(records.constLast().value(u"msg"_s).toString(), u"kept critical"_s);
    }

    void testRemovesOldFilesBeyondDirectorySize()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        for (auto i = 0; i < 4; ++i) {
            QFile old(dir.filePath(u"structured-big%1.jsonl"_s.arg(i)));
            QVERIFY(old.open(QIODevice::WriteOnly));
            old.write(QByteArray(1000, 'x'));
            QVERIFY(old.flush());
            QVERIFY(old.setFileTime(QDateTime::currentDateTimeUtc().addDays(-10 + i), QFileDevice::FileModificationTime));
            old.close();
        }

        StructuredLogSink sink({.directory = dir.path(), .sessionId = u"new"_s, .maxFileBytes = 1000, .maxDirectoryBytes = 3500});

        const auto files = QDir(dir.path()).entryList({u"structured-*.jsonl"_s}, QDir::Files, QDir::Name);
        QCOMPARE(files, QStringList({u"structured-big2.jsonl"_s, u"structured-big3.jsonl"_s, u"structured-new.jsonl"_s}));
    }

    void testRecentRecordsIncludeUnwrittenInfo()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        StructuredLogSink sink({.directory = dir.path(), .sessionId = u"recent"_s, .recentCapacity = 5});

        for (auto i = 0; i < 8; ++i) {
            auto record = makeRecord(QtInfoMsg, u"info %1"_s.arg(i));
            record.line = i;
            sink.write(record);
        }
        sink.write(QtDebugMsg, QMessageLogContext("a.cpp", 1, "", "nextcloud.test"), u"debug is not kept"_s);
        sink.flush();
        QCOMPARE(readRecords(sink.currentFilePath()).size(), 1);

        const auto recentPath = dir.filePath(u"recent.jsonl"_s);
        QVERIFY(sink.tryWriteRecentRecords(recentPath));
        auto messages = QStringList{};
        for (const auto &record : readRecords(recentPath)) {
            messages.append(record.value(u"msg"_s).toString());
        }
        QCOMPARE(messages, QStringList({u"info 3"_s, u"info 4"_s, u"info 5"_s, u"info 6"_s, u"info 7"_s}));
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
            qWarning("chained message");
            sink->flush();

            QCOMPARE(previousHandlerCalls, 1);
            const auto records = readRecords(sink->currentFilePath());
            QCOMPARE(records.size(), 2);
            QCOMPARE(records.at(1).value(u"msg"_s).toString(), u"chained message"_s);
        }

        QCOMPARE(StructuredLogSink::instance(), nullptr);
        qWarning("after uninstall");
        QCOMPARE(previousHandlerCalls, 2);
        qInstallMessageHandler(original);
    }
};

QTEST_GUILESS_MAIN(TestModernStructuredLogSink)
#include "testmodernstructuredlogsink.moc"
