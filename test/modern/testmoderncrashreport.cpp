/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include <QtTest>

#include "modern/diagnostics/crashhandler.h"
#include "modern/diagnostics/crashreport.h"
#include "modern/diagnostics/structuredlogsink.h"

#include <QTemporaryDir>

using namespace Qt::StringLiterals;
using OCC::Modern::CrashReport;
using OCC::Modern::StructuredLogSink;

namespace
{

const auto sessionId = u"20261206-134318-4242"_s;

const auto sampleCrashText =
    u"time_utc: 2026-12-06T13:50:01.250Z\n"
    "session: 20261206-134318-4242\n"
    "process_id: 4242\n"
    "thread_id: 777\n"
    "exception: EXCEPTION_ACCESS_VIOLATION (0xC0000005)\n"
    "address: 0x00007ff612345678\n"
    "detail: read of address 0x0000000000000000\n"
    "minidump: minidump.dmp\n"
    "stack:\n"
    "#00 0x00007ff612345678 nextcloud+0x5678 OCC::Folder::slotItemCompleted+0x12 (C:\\src\\gui\\folder.cpp:1470)\n"
    "#01 0x00007ff612340000 nextcloud+0x1000 OCC::SyncEngine::itemCompleted+0x40\n"_s;

void writeFile(const QString &path, const QByteArray &content)
{
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(content);
}

/** Writes a session log with @p count messages, split over files of at most @p maxFileBytes. */
void writeSessionLog(const QString &logDirectory, const int count, const qint64 maxFileBytes)
{
    StructuredLogSink sink({.directory = logDirectory, .sessionId = sessionId, .maxFileBytes = maxFileBytes, .maxRepeatsPerWindow = count});
    const auto context = QMessageLogContext("src/gui/folder.cpp", 10, "fn()", "nextcloud.gui.folder");
    for (auto i = 0; i < count; ++i) {
        sink.write(QtWarningMsg, context, u"message %1"_s.arg(i));
    }
    sink.flush();
}

}

class TestModernCrashReport : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void testCrashTextField()
    {
        QCOMPARE(CrashReport::crashTextField(sampleCrashText, u"session"_s), sessionId);
        QCOMPARE(CrashReport::crashTextField(sampleCrashText, u"exception"_s), u"EXCEPTION_ACCESS_VIOLATION (0xC0000005)"_s);
        QCOMPARE(CrashReport::crashTextField(u"session: abc\r\n"_s, u"session"_s), u"abc"_s);
        QCOMPARE(CrashReport::crashTextField(sampleCrashText, u"missing"_s), QString{});
        QCOMPARE(CrashReport::crashTextField(QString{}, u"session"_s), QString{});
    }

    void testFormatLogLine()
    {
        const auto line = CrashReport::formatLogLine(QJsonObject{
            {u"ts"_s, u"2026-12-06T13:50:00.000Z"_s},
            {u"lvl"_s, u"warning"_s},
            {u"cat"_s, u"nextcloud.sync"_s},
            {u"file"_s, u"C:/src/libsync/owncloudpropagator.cpp"_s},
            {u"line"_s, 99},
            {u"msg"_s, u"first\nsecond"_s},
        });
        QCOMPARE(line, u"2026-12-06T13:50:00.000Z [warning] nextcloud.sync owncloudpropagator.cpp:99: first second"_s);

        const auto withoutFile = CrashReport::formatLogLine(QJsonObject{{u"ts"_s, u"t"_s}, {u"lvl"_s, u"info"_s}, {u"cat"_s, u"c"_s}, {u"msg"_s, u"m"_s}});
        QCOMPARE(withoutFile, u"t [info] c: m"_s);
    }

    void testReadSessionLogReturnsTailAcrossFiles()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        writeSessionLog(dir.path(), 60, 1500);
        QVERIFY(QDir(dir.path()).entryList({u"*.jsonl"_s}).size() > 2);

        auto sessionRecord = QJsonObject{};
        const auto lines = CrashReport::readSessionLog(dir.path(), sessionId, 25, &sessionRecord);
        QCOMPARE(lines.size(), 25);
        QVERIFY(lines.constFirst().endsWith(u"message 35"_s));
        QVERIFY(lines.constLast().endsWith(u"message 59"_s));
        for (const auto &line : lines) {
            QVERIFY(!line.contains(u"session start"_s));
        }
        QCOMPARE(sessionRecord.value(u"session"_s).toString(), sessionId);
        QVERIFY(!sessionRecord.value(u"version"_s).toString().isEmpty());
    }

    void testReadSessionLogIgnoresOtherSessions()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        {
            StructuredLogSink other({.directory = dir.path(), .sessionId = sessionId + u"9"_s});
            other.write(QtWarningMsg, QMessageLogContext(), u"other session"_s);
        }

        auto sessionRecord = QJsonObject{};
        QVERIFY(CrashReport::readSessionLog(dir.path(), sessionId, 10, &sessionRecord).isEmpty());
        QVERIFY(sessionRecord.isEmpty());
    }

    void testBuildMarkdown()
    {
        const auto sessionRecord = QJsonObject{
            {u"app"_s, u"Nextcloud"_s},
            {u"version"_s, u"35.0.0"_s},
            {u"commit"_s, u"abc123"_s},
            {u"os"_s, u"Windows 11 Version 24H2"_s},
            {u"kernel"_s, u"10.0.26100"_s},
            {u"arch"_s, u"x86_64"_s},
            {u"qt"_s, u"6.11.2"_s},
        };
        const auto report = CrashReport::buildMarkdown(u"/tmp/crashes/x"_s, sampleCrashText, sessionRecord, {u"line one"_s, u"line two"_s});

        QVERIFY(report.startsWith(u"# Nextcloud crash report\n"_s));
        QVERIFY(report.contains(u"| Version | 35.0.0 |"_s));
        QVERIFY(report.contains(u"| Git commit | abc123 |"_s));
        QVERIFY(report.contains(u"| OS | Windows 11 Version 24H2 (kernel 10.0.26100, x86_64) |"_s));
        QVERIFY(report.contains(u"| Time (UTC) | 2026-12-06T13:50:01.250Z |"_s));
        QVERIFY(report.contains(u"exception: EXCEPTION_ACCESS_VIOLATION (0xC0000005)"_s));
        QVERIFY(report.contains(u"## Stack trace (crashing thread)\n\n````\n#00 0x00007ff612345678"_s));
        QVERIFY(report.contains(u"folder.cpp:1470"_s));
        QVERIFY(report.contains(u"## Last 2 log lines before the crash\n\n````\nline one\nline two\n````"_s));

        const auto exceptionSection = report.section(u"## Exception"_s, 1).section(u"## Stack trace"_s, 0, 0);
        QVERIFY(!exceptionSection.contains(u"#00"_s));
    }

    void testBuildMarkdownWithoutStackOrLog()
    {
        const auto report = CrashReport::buildMarkdown(u"/tmp/x"_s, u"session: s\nexception: SIGSEGV (11)\n"_s, {}, {});
        QVERIFY(report.contains(u"No stack trace was captured."_s));
        QVERIFY(report.contains(u"No structured log was found for this session."_s));
        QVERIFY(report.contains(u"| Version | unknown |"_s));
        QVERIFY(report.contains(u"| Time (UTC) | unknown |"_s));
    }

    void testGeneratePendingReports()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto logDirectory = dir.filePath(u"logs"_s);
        const auto crashRoot = dir.filePath(u"crashes"_s);
        writeSessionLog(logDirectory, 5, 1024 * 1024);

        const auto crashDir = QDir(crashRoot).filePath(sessionId);
        QVERIFY(QDir().mkpath(crashDir));
        writeFile(QDir(crashDir).filePath(QString::fromLatin1(OCC::Modern::CrashHandler::crashTextFileName)), sampleCrashText.toUtf8());

        const auto alreadyReported = QDir(crashRoot).filePath(u"old"_s);
        QVERIFY(QDir().mkpath(alreadyReported));
        writeFile(QDir(alreadyReported).filePath(QString::fromLatin1(OCC::Modern::CrashHandler::crashTextFileName)), "session: old\n");
        writeFile(QDir(alreadyReported).filePath(QString::fromLatin1(CrashReport::reportFileName)), "existing");

        QVERIFY(QDir().mkpath(QDir(crashRoot).filePath(u"empty"_s)));

        const auto reports = CrashReport::generatePendingReports(crashRoot, logDirectory);
        const auto expectedReport = QDir(crashDir).filePath(QString::fromLatin1(CrashReport::reportFileName));
        QCOMPARE(reports, QStringList{expectedReport});

        QFile report(expectedReport);
        QVERIFY(report.open(QIODevice::ReadOnly));
        const auto content = QString::fromUtf8(report.readAll());
        QVERIFY(content.contains(u"## Last 5 log lines before the crash"_s));
        QVERIFY(content.contains(u"message 4"_s));

        QFile existing(QDir(alreadyReported).filePath(QString::fromLatin1(CrashReport::reportFileName)));
        QVERIFY(existing.open(QIODevice::ReadOnly));
        QCOMPARE(existing.readAll(), QByteArray("existing"));

        QVERIFY(CrashReport::generatePendingReports(crashRoot, logDirectory).isEmpty());
    }

    void testGeneratePendingReportsPrefersRecentLog()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto logDirectory = dir.filePath(u"logs"_s);
        const auto crashRoot = dir.filePath(u"crashes"_s);
        writeSessionLog(logDirectory, 3, 1024 * 1024);

        const auto crashDir = QDir(crashRoot).filePath(sessionId);
        QVERIFY(QDir().mkpath(crashDir));
        writeFile(QDir(crashDir).filePath(QString::fromLatin1(OCC::Modern::CrashHandler::crashTextFileName)), sampleCrashText.toUtf8());
        writeFile(QDir(crashDir).filePath(QString::fromLatin1(OCC::Modern::CrashHandler::recentLogFileName)),
                  R"({"ts":"t1","lvl":"info","cat":"nextcloud.sync.discovery","msg":"recent info"})"
                  "\n"
                  R"({"ts":"t2","lvl":"warning","cat":"nextcloud.sync.engine","msg":"recent warning"})"
                  "\n");

        const auto reports = CrashReport::generatePendingReports(crashRoot, logDirectory);
        QCOMPARE(reports.size(), 1);
        QFile report(reports.constFirst());
        QVERIFY(report.open(QIODevice::ReadOnly));
        const auto content = QString::fromUtf8(report.readAll());
        QVERIFY(content.contains(u"## Last 2 log lines before the crash"_s));
        QVERIFY(content.contains(u"t1 [info] nextcloud.sync.discovery: recent info"_s));
        QVERIFY(!content.contains(u"message 0"_s));
        QVERIFY(content.contains(u"| Version | "_s));
        QVERIFY(!content.contains(u"| Version | unknown |"_s));
    }
};

QTEST_GUILESS_MAIN(TestModernCrashReport)
#include "testmoderncrashreport.moc"
