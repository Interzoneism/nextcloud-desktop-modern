/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#pragma once

#include <QJsonObject>
#include <QString>
#include <QStringList>

namespace OCC::Modern
{

/**
 * @brief Turns the raw files written by the crash handler into `crash-report.md`.
 *
 * The report is self-contained so it can be pasted into an issue or handed to an AI agent:
 * environment, exception, stack trace and the last log lines of the crashed session.
 */
class CrashReport
{
public:
    static constexpr auto reportFileName = "crash-report.md";
    static constexpr auto defaultLogLineCount = 300;

    /** @brief Writes a report into every crash folder below @p crashRoot that has none yet. Returns the new report paths. */
    static QStringList generatePendingReports(const QString &crashRoot, const QString &logDirectory, int maxLogLines = defaultLogLineCount);

    /** @brief Builds the report text for one crash. */
    [[nodiscard]] static QString
    buildMarkdown(const QString &crashFolder, const QString &crashText, const QJsonObject &sessionRecord, const QStringList &logLines);

    /**
     * @brief Returns the last @p maxLines formatted log lines of a session, oldest first.
     * @param sessionRecord Receives the session record from the first log file, if there is one.
     */
    [[nodiscard]] static QStringList readSessionLog(const QString &logDirectory, const QString &sessionId, int maxLines, QJsonObject *sessionRecord);

    /** @brief Formats one structured log record as a single human-readable line. */
    [[nodiscard]] static QString formatLogLine(const QJsonObject &record);

    /** @brief Returns the value of a `key: value` line in crash.txt, or an empty string. */
    [[nodiscard]] static QString crashTextField(const QString &crashText, const QString &key);
};

}
