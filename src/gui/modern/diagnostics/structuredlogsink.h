/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#pragma once

#include <QDateTime>
#include <QFile>
#include <QMutex>
#include <QString>
#include <QtGlobal>

#include <memory>

namespace OCC::Modern
{

/**
 * @brief Writes log messages as JSON Lines, one file per session.
 *
 * Each process writes to its own file `structured-<session>.jsonl` so that a second
 * instance never interferes with the first. A file that grows past the size limit is
 * continued in `structured-<session>-<n>.jsonl`. The first record of every file is a
 * `session` record describing the environment.
 */
class StructuredLogSink
{
public:
    struct Options {
        QString directory;
        QString sessionId;
        qint64 maxFileBytes = 20 * 1024 * 1024;
        int maxFiles = 30;
        QtMsgType minimumLevel = QtInfoMsg;
    };

    struct Record {
        QDateTime timestamp;
        QtMsgType type = QtInfoMsg;
        QString category;
        QString message;
        QString file;
        int line = 0;
        QString function;
        quint64 threadId = 0;
        QString sessionId;
    };

    explicit StructuredLogSink(Options options);
    ~StructuredLogSink();

    StructuredLogSink(const StructuredLogSink &) = delete;
    StructuredLogSink &operator=(const StructuredLogSink &) = delete;

    /** @brief Creates the global sink and chains it in front of the current Qt message handler. */
    static StructuredLogSink *install(Options options);

    /** @brief The sink created by install(), or nullptr. */
    static StructuredLogSink *instance();

    void write(QtMsgType type, const QMessageLogContext &context, const QString &message);
    void write(const Record &record);

    /** @brief Flushes buffered output. Never blocks: skipped if another thread is writing. */
    void tryFlush();
    void flush();

    [[nodiscard]] QString currentFilePath() const;
    [[nodiscard]] QString sessionId() const;
    [[nodiscard]] QString directory() const;

    /** @brief File name prefix shared by all files of a session. */
    [[nodiscard]] static QString filePrefixForSession(const QString &sessionId);

    [[nodiscard]] static QByteArray formatRecord(const Record &record);
    [[nodiscard]] static QByteArray formatSessionRecord(const QString &sessionId, const QDateTime &timestamp);

    /** @brief Replaces passwords, tokens and authorization headers with a placeholder. */
    [[nodiscard]] static QString redactSecrets(const QString &text);

    [[nodiscard]] static QString levelName(QtMsgType type);

    /** @brief Orders message types by severity; QtMsgType values themselves are not ordered. */
    [[nodiscard]] static int severity(QtMsgType type);

private:
    bool openNextFileNoLock();
    void removeOldFilesNoLock();

    Options _options;
    std::unique_ptr<QFile> _file;
    qint64 _fileBytes = 0;
    int _fileIndex = 0;
    mutable QMutex _mutex;
};

}
