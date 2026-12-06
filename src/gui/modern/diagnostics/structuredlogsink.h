/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#pragma once

#include <QByteArray>
#include <QDateTime>
#include <QFile>
#include <QHash>
#include <QList>
#include <QMutex>
#include <QString>
#include <QStringList>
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
 *
 * Only warnings and errors are written by default, plus info messages from a short list of
 * low-volume categories. A source location that logs more than a set number of times per
 * window is suppressed until the window ends, and a session stops writing ordinary messages
 * once it reaches its size limit. The last info-and-above messages of every category are kept
 * in memory so that a crash report still has the full context.
 */
class StructuredLogSink
{
public:
    struct Options {
        QString directory;
        QString sessionId;
        /** Messages below this level are not written, except info messages of infoCategories. */
        QtMsgType minimumLevel = QtWarningMsg;
        qint64 maxFileBytes = 10 * 1024 * 1024;
        /** After this many bytes, a session writes only critical and fatal messages. */
        qint64 maxSessionBytes = 50 * 1024 * 1024;
        /** Older session files are removed at startup until the folder is below this size. */
        qint64 maxDirectoryBytes = 200 * 1024 * 1024;
        int maxFiles = 30;
        /** How often one source location may log per window before it is suppressed. */
        int maxRepeatsPerWindow = 20;
        int repeatWindowMs = 60 * 1000;
        /** Number of recent messages kept in memory for crash reports. */
        int recentCapacity = 1000;
        /** Category prefixes whose info messages are written, e.g. "nextcloud.gui.application". */
        QStringList infoCategories = {};
    };

    struct Record {
        QDateTime timestamp;
        QtMsgType type = QtInfoMsg;
        QString category;
        QString message;
        QString file;
        int line = 0;
        quint64 threadId = 0;
        QString sessionId;
    };

    /** @brief Low-volume categories whose info messages help to understand a problem. */
    static QStringList defaultInfoCategories();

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

    /**
     * @brief Writes the in-memory recent messages to @p path, oldest first.
     *
     * Never blocks: returns false if another thread is writing. Meant for the crash handler.
     */
    bool tryWriteRecentRecords(const QString &path);

    [[nodiscard]] QString currentFilePath() const;
    [[nodiscard]] QString sessionId() const;
    [[nodiscard]] QString directory() const;
    [[nodiscard]] qint64 sessionBytes() const;

    /** @brief File name prefix shared by all files of a session. */
    [[nodiscard]] static QString filePrefixForSession(const QString &sessionId);

    [[nodiscard]] static QByteArray formatRecord(const Record &record);
    [[nodiscard]] static QByteArray formatSessionRecord(const QString &sessionId, const QDateTime &timestamp);

    /** @brief Shortens a build path such as `D:\a\repo\src\libsync\discovery.cpp` to `src/libsync/discovery.cpp`. */
    [[nodiscard]] static QString sourceRelativePath(const QString &path);

    /** @brief Replaces passwords, tokens and authorization headers with a placeholder. */
    [[nodiscard]] static QString redactSecrets(const QString &text);

    [[nodiscard]] static QString levelName(QtMsgType type);

    /** @brief Orders message types by severity; QtMsgType values themselves are not ordered. */
    [[nodiscard]] static int severity(QtMsgType type);

private:
    struct RepeatState {
        qint64 windowStartMs = 0;
        int count = 0;
        int suppressed = 0;
        Record lastRecord;
    };

    [[nodiscard]] bool isPersisted(const Record &record) const;
    /** Returns false if the record is suppressed as a repeat; may first write a summary of earlier suppressions. */
    bool passRepeatLimitNoLock(const Record &record, qint64 nowMs);
    void writeSuppressionSummaryNoLock(const RepeatState &state);
    void writeLineNoLock(const QByteArray &line, QtMsgType type);
    void appendNoLock(const QByteArray &line, bool flush);
    void rememberNoLock(const QByteArray &line);
    bool openNextFileNoLock();
    void removeOldFilesNoLock();

    Options _options;
    std::unique_ptr<QFile> _file;
    qint64 _fileBytes = 0;
    qint64 _sessionBytes = 0;
    bool _sessionLimitReached = false;
    int _fileIndex = 0;
    QHash<QString, RepeatState> _repeats;
    QList<QByteArray> _recent;
    int _recentNext = 0;
    mutable QMutex _mutex;
};

}
