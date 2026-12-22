/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "crashreport.h"

#include "crashhandler.h"
#include "structuredlogsink.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace OCC::Modern
{

namespace
{

constexpr auto codeFence = "````";

QJsonObject parseJsonLine(const QByteArray &line)
{
    return QJsonDocument::fromJson(line.trimmed()).object();
}

/** Index of a session log file: 0 for `structured-<s>.jsonl`, n for `structured-<s>-<n>.jsonl`. */
int sessionFileIndex(const QString &fileName, const QString &prefix)
{
    static const auto suffixPattern = QRegularExpression(u"^-(\\d+)\\.jsonl$"_s);
    const auto rest = fileName.mid(prefix.size());
    if (rest == ".jsonl"_L1) {
        return 0;
    }
    const auto match = suffixPattern.match(rest);
    return match.hasMatch() ? match.captured(1).toInt() : -1;
}

QStringList sessionLogFiles(const QString &logDirectory, const QString &sessionId)
{
    const auto prefix = StructuredLogSink::filePrefixForSession(sessionId);
    auto indexedFiles = QList<std::pair<int, QString>>{};
    const auto entries = QDir(logDirectory).entryInfoList({prefix + u"*.jsonl"_s}, QDir::Files);
    for (const auto &entry : entries) {
        const auto index = sessionFileIndex(entry.fileName(), prefix);
        if (index >= 0) {
            indexedFiles.append({index, entry.absoluteFilePath()});
        }
    }
    std::sort(indexedFiles.begin(), indexedFiles.end());

    auto files = QStringList{};
    for (const auto &[index, path] : indexedFiles) {
        files.append(path);
    }
    return files;
}

/** Formats every record of a JSON Lines log file, skipping the session records. */
QStringList formattedLogLines(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    auto lines = QStringList{};
    while (!file.atEnd()) {
        const auto record = parseJsonLine(file.readLine());
        if (record.isEmpty() || record.contains(u"version"_s)) {
            continue;
        }
        lines.append(CrashReport::formatLogLine(record));
    }
    return lines;
}

QString fieldOr(const QJsonObject &object, const QString &key, const QString &fallback)
{
    const auto value = object.value(key).toString();
    return value.isEmpty() ? fallback : value;
}

}

QStringList CrashReport::generatePendingReports(const QString &crashRoot, const QString &logDirectory, const int maxLogLines)
{
    auto newReports = QStringList{};
    const auto crashFolders = QDir(crashRoot).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const auto &folder : crashFolders) {
        const auto crashDir = QDir(folder.absoluteFilePath());
        const auto reportPath = crashDir.filePath(QString::fromLatin1(reportFileName));
        if (QFile::exists(reportPath)) {
            continue;
        }

        QFile crashTextFile(crashDir.filePath(QString::fromLatin1(CrashHandler::crashTextFileName)));
        if (!crashTextFile.open(QIODevice::ReadOnly)) {
            continue;
        }
        const auto crashText = QString::fromUtf8(crashTextFile.readAll());
        crashTextFile.close();

        auto sessionId = crashTextField(crashText, u"session"_s);
        if (sessionId.isEmpty()) {
            sessionId = folder.fileName();
        }
        auto sessionRecord = QJsonObject{};
        auto logLines = readSessionLog(logDirectory, sessionId, maxLogLines, &sessionRecord);
        // The in-memory log dumped at crash time also holds info messages that were not written to disk.
        const auto recentLines = formattedLogLines(crashDir.filePath(QString::fromLatin1(CrashHandler::recentLogFileName)));
        if (!recentLines.isEmpty()) {
            logLines = recentLines.mid(qMax(0, recentLines.size() - maxLogLines));
        }

        QSaveFile report(reportPath);
        if (!report.open(QIODevice::WriteOnly)) {
            continue;
        }
        report.write(buildMarkdown(folder.absoluteFilePath(), crashText, sessionRecord, logLines).toUtf8());
        if (report.commit()) {
            newReports.append(reportPath);
        }
    }
    return newReports;
}

QString CrashReport::buildMarkdown(const QString &crashFolder, const QString &crashText, const QJsonObject &sessionRecord, const QStringList &logLines)
{
    const auto unknown = u"unknown"_s;
    const auto stackStart = crashText.indexOf(u"\nstack:"_s);
    const auto stack = stackStart >= 0 ? crashText.mid(stackStart + 1).section(u'\n', 1).trimmed() : QString{};
    const auto header = stackStart >= 0 ? crashText.left(stackStart).trimmed() : crashText.trimmed();
    const auto fence = QString::fromLatin1(codeFence);

    auto report = QString{};
    report += u"# %1 crash report\n\n"_s.arg(fieldOr(sessionRecord, u"app"_s, u"Nextcloud"_s));
    report +=
        u"> **For the developer or AI agent reading this:** the desktop client crashed. This file is self-contained. "
        "Start with *Exception* and *Stack trace*; frames that point into `src/` name the source file and line when "
        "debug symbols (`.pdb`) were installed. The minidump next to this file can be opened with WinDbg, "
        "e.g. `cdb -z minidump.dmp -c \"!analyze -v; q\"`. The log section shows what the client did right before "
        "the crash. Secrets were removed from the log.\n\n"_s;

    report += u"## Summary\n\n"_s;
    report += u"| | |\n|---|---|\n"_s;
    const auto crashTime = crashTextField(crashText, u"time_utc"_s);
    report += u"| Time (UTC) | %1 |\n"_s.arg(crashTime.isEmpty() ? unknown : crashTime);
    report += u"| Version | %1 |\n"_s.arg(fieldOr(sessionRecord, u"version"_s, unknown));
    report += u"| Git commit | %1 |\n"_s.arg(fieldOr(sessionRecord, u"commit"_s, unknown));
    report += u"| OS | %1 (kernel %2, %3) |\n"_s.arg(fieldOr(sessionRecord, u"os"_s, unknown),
                                                     fieldOr(sessionRecord, u"kernel"_s, unknown),
                                                     fieldOr(sessionRecord, u"arch"_s, unknown));
    report += u"| Qt | %1 |\n"_s.arg(fieldOr(sessionRecord, u"qt"_s, unknown));
    report += u"| Session | %1 |\n"_s.arg(crashTextField(crashText, u"session"_s));
    report += u"| Crash folder | `%1` |\n\n"_s.arg(QDir::toNativeSeparators(crashFolder));

    report += u"## Exception\n\n%1\n%2\n%1\n\n"_s.arg(fence, header);

    report += u"## Stack trace (crashing thread)\n\n"_s;
    if (stack.isEmpty()) {
        report += u"No stack trace was captured.\n\n"_s;
    } else {
        report += u"%1\n%2\n%1\n\n"_s.arg(fence, stack);
    }

    report += u"## Last %1 log lines before the crash\n\n"_s.arg(logLines.size());
    if (logLines.isEmpty()) {
        report += u"No structured log was found for this session.\n"_s;
    } else {
        report += u"%1\n%2\n%1\n"_s.arg(fence, logLines.join(u'\n'));
    }
    return report;
}

QStringList CrashReport::readSessionLog(const QString &logDirectory, const QString &sessionId, const int maxLines, QJsonObject *sessionRecord)
{
    const auto files = sessionLogFiles(logDirectory, sessionId);
    auto lines = QStringList{};

    for (auto fileIt = files.crbegin(); fileIt != files.crend() && lines.size() < maxLines; ++fileIt) {
        const auto fileLines = formattedLogLines(*fileIt);
        const auto missing = maxLines - lines.size();
        lines = fileLines.mid(qMax(0, fileLines.size() - missing)) + lines;
    }

    if (sessionRecord && !files.isEmpty()) {
        QFile firstFile(files.constFirst());
        if (firstFile.open(QIODevice::ReadOnly)) {
            *sessionRecord = parseJsonLine(firstFile.readLine());
        }
    }
    return lines;
}

QString CrashReport::formatLogLine(const QJsonObject &record)
{
    auto line = u"%1 [%2] %3"_s.arg(record.value(u"ts"_s).toString(), record.value(u"lvl"_s).toString(), record.value(u"cat"_s).toString());
    const auto file = record.value(u"file"_s).toString();
    if (!file.isEmpty()) {
        line += u" %1:%2"_s.arg(QFileInfo(file).fileName()).arg(record.value(u"line"_s).toInt());
    }
    line += u": "_s + record.value(u"msg"_s).toString().replace(u'\n', u' ');
    return line;
}

QString CrashReport::crashTextField(const QString &crashText, const QString &key)
{
    const auto prefix = QString(key + u": "_s);
    const auto lines = crashText.split(u'\n');
    for (const auto &line : lines) {
        if (line.startsWith(prefix)) {
            return line.mid(prefix.size()).trimmed();
        }
    }
    return {};
}

}
