/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "structuredlogsink.h"

#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSysInfo>
#include <QThread>

#include <algorithm>

#include "config.h"
#include "version.h"

using namespace Qt::StringLiterals;

namespace OCC::Modern
{

namespace
{

StructuredLogSink *s_instance = nullptr;
QtMessageHandler s_previousHandler = nullptr;
thread_local bool s_isWriting = false;

constexpr auto fileSuffix = ".jsonl";
constexpr auto redactedPlaceholder = "<redacted>";
constexpr auto sessionCategory = "nextcloud.modern.session";

void chainedMessageHandler(const QtMsgType type, const QMessageLogContext &context, const QString &message)
{
    if (s_instance) {
        s_instance->write(type, context, message);
        if (type == QtFatalMsg) {
            s_instance->flush();
        }
    }
    if (s_previousHandler) {
        s_previousHandler(type, context, message);
    }
}

}

QStringList StructuredLogSink::defaultInfoCategories()
{
    return {
        u"nextcloud.modern"_s,
        u"nextcloud.gui.application"_s,
        u"nextcloud.gui.account"_s,
        u"nextcloud.gui.folder.manager"_s,
        u"nextcloud.gui.updater"_s,
        u"nextcloud.gui.networkinformation"_s,
        u"nextcloud.sync.connectionvalidator"_s,
        u"nextcloud.sync.safety"_s,
    };
}

StructuredLogSink::StructuredLogSink(Options options)
    : _options(std::move(options))
{
    QDir().mkpath(_options.directory);
    QMutexLocker lock(&_mutex);
    _recent.reserve(qMax(0, _options.recentCapacity));
    removeOldFilesNoLock();
    openNextFileNoLock();
}

StructuredLogSink::~StructuredLogSink()
{
    if (s_instance == this) {
        qInstallMessageHandler(s_previousHandler);
        s_instance = nullptr;
        s_previousHandler = nullptr;
    }

    QMutexLocker lock(&_mutex);
    for (const auto &state : std::as_const(_repeats)) {
        if (state.suppressed > 0) {
            writeSuppressionSummaryNoLock(state);
        }
    }
    if (_file) {
        _file->flush();
    }
}

StructuredLogSink *StructuredLogSink::install(Options options)
{
    if (s_instance) {
        return s_instance;
    }
    // Intentionally leaked: the sink must outlive every static destructor that may still log.
    s_instance = new StructuredLogSink(std::move(options));
    s_previousHandler = qInstallMessageHandler(chainedMessageHandler);
    return s_instance;
}

StructuredLogSink *StructuredLogSink::instance()
{
    return s_instance;
}

void StructuredLogSink::write(const QtMsgType type, const QMessageLogContext &context, const QString &message)
{
    // Debug messages are neither kept in memory nor written unless explicitly requested.
    if (type == QtDebugMsg && _options.minimumLevel != QtDebugMsg) {
        return;
    }

    Record record;
    record.timestamp = QDateTime::currentDateTimeUtc();
    record.type = type;
    record.category = QString::fromLatin1(context.category ? context.category : "default");
    record.message = message;
    record.file = sourceRelativePath(QString::fromUtf8(context.file));
    record.line = context.line;
    record.threadId = reinterpret_cast<quintptr>(QThread::currentThreadId());
    record.sessionId = _options.sessionId;
    write(record);
}

void StructuredLogSink::write(const Record &record)
{
    // Writing may itself log (e.g. a QFile warning); dropping that message avoids recursion.
    if (s_isWriting) {
        return;
    }
    s_isWriting = true;

    const auto line = formatRecord(record);
    const auto persisted = isPersisted(record);
    {
        QMutexLocker lock(&_mutex);
        rememberNoLock(line);
        if (persisted && passRepeatLimitNoLock(record, record.timestamp.toMSecsSinceEpoch())) {
            writeLineNoLock(line, record.type);
        }
    }

    s_isWriting = false;
}

void StructuredLogSink::tryFlush()
{
    if (_mutex.tryLock()) {
        if (_file) {
            _file->flush();
        }
        _mutex.unlock();
    }
}

void StructuredLogSink::flush()
{
    QMutexLocker lock(&_mutex);
    if (_file) {
        _file->flush();
    }
}

bool StructuredLogSink::tryWriteRecentRecords(const QString &path)
{
    if (!_mutex.tryLock()) {
        return false;
    }

    QFile file(path);
    const auto opened = file.open(QIODevice::WriteOnly | QIODevice::Truncate);
    if (opened) {
        const auto count = _recent.size();
        const auto oldest = count < _options.recentCapacity ? 0 : _recentNext;
        for (auto i = 0; i < count; ++i) {
            file.write(_recent.at((oldest + i) % count));
        }
    }
    _mutex.unlock();
    return opened;
}

QString StructuredLogSink::currentFilePath() const
{
    QMutexLocker lock(&_mutex);
    return _file ? _file->fileName() : QString{};
}

QString StructuredLogSink::sessionId() const
{
    return _options.sessionId;
}

QString StructuredLogSink::directory() const
{
    return _options.directory;
}

qint64 StructuredLogSink::sessionBytes() const
{
    QMutexLocker lock(&_mutex);
    return _sessionBytes;
}

QString StructuredLogSink::filePrefixForSession(const QString &sessionId)
{
    return u"structured-"_s + sessionId;
}

QByteArray StructuredLogSink::formatRecord(const Record &record)
{
    QJsonObject object{
        {u"ts"_s, record.timestamp.toUTC().toString(Qt::ISODateWithMs)},
        {u"lvl"_s, levelName(record.type)},
        {u"cat"_s, record.category},
        {u"msg"_s, redactSecrets(record.message)},
        {u"thr"_s, QString::number(record.threadId, 16)},
        {u"session"_s, record.sessionId},
    };
    if (!record.file.isEmpty()) {
        object.insert(u"file"_s, record.file);
        object.insert(u"line"_s, record.line);
    }
    return QJsonDocument(object).toJson(QJsonDocument::Compact) + '\n';
}

QByteArray StructuredLogSink::formatSessionRecord(const QString &sessionId, const QDateTime &timestamp)
{
    QJsonObject object{
        {u"ts"_s, timestamp.toUTC().toString(Qt::ISODateWithMs)},
        {u"lvl"_s, u"info"_s},
        {u"cat"_s, QString::fromLatin1(sessionCategory)},
        {u"msg"_s, u"session start"_s},
        {u"session"_s, sessionId},
        {u"app"_s, QString::fromLatin1(APPLICATION_NAME)},
        {u"version"_s, QString::fromLatin1(MIRALL_VERSION_STRING)},
#ifdef GIT_SHA1
        {u"commit"_s, QString::fromLatin1(GIT_SHA1)},
#endif
        {u"qt"_s, QString::fromLatin1(qVersion())},
        {u"os"_s, QSysInfo::prettyProductName()},
        {u"kernel"_s, QSysInfo::kernelVersion()},
        {u"arch"_s, QSysInfo::currentCpuArchitecture()},
        {u"build_abi"_s, QSysInfo::buildAbi()},
    };
    return QJsonDocument(object).toJson(QJsonDocument::Compact) + '\n';
}

QString StructuredLogSink::sourceRelativePath(const QString &path)
{
    auto normalized = path;
    normalized.replace(u'\\', u'/');
    for (const auto &root : {u"/src/"_s, u"/test/"_s}) {
        const auto index = normalized.indexOf(root);
        if (index >= 0) {
            return normalized.mid(index + 1);
        }
    }
    return normalized;
}

QString StructuredLogSink::redactSecrets(const QString &text)
{
    static const auto authorizationHeader =
        QRegularExpression(u"(authorization\\s*[:=]\\s*(?:basic|bearer)\\s+)[^\\s\"',;]+"_s, QRegularExpression::CaseInsensitiveOption);
    static const auto keyValueSecret =
        QRegularExpression(u"((?:password|passwd|app_?password|access_?token|refresh_?token|token|secret|client_secret)\"?\\s*[:=]\\s*\"?)[^\\s\"&,;]+"_s,
                           QRegularExpression::CaseInsensitiveOption);
    static const auto appPassword = QRegularExpression(u"\\b[A-Za-z0-9]{5}(?:-[A-Za-z0-9]{5}){4}\\b"_s);
    static const auto loginFlowAppPassword = QRegularExpression(u"\\b[A-Za-z0-9]{72}\\b"_s);

    auto result = text;
    const auto placeholder = QString::fromLatin1(redactedPlaceholder);
    result.replace(authorizationHeader, u"\\1"_s + placeholder);
    result.replace(keyValueSecret, u"\\1"_s + placeholder);
    result.replace(appPassword, placeholder);
    result.replace(loginFlowAppPassword, placeholder);
    return result;
}

QString StructuredLogSink::levelName(const QtMsgType type)
{
    switch (type) {
    case QtDebugMsg:
        return u"debug"_s;
    case QtInfoMsg:
        return u"info"_s;
    case QtWarningMsg:
        return u"warning"_s;
    case QtCriticalMsg:
        return u"critical"_s;
    case QtFatalMsg:
        return u"fatal"_s;
    }
    return u"unknown"_s;
}

int StructuredLogSink::severity(const QtMsgType type)
{
    switch (type) {
    case QtDebugMsg:
        return 0;
    case QtInfoMsg:
        return 1;
    case QtWarningMsg:
        return 2;
    case QtCriticalMsg:
        return 3;
    case QtFatalMsg:
        return 4;
    }
    return 0;
}

bool StructuredLogSink::isPersisted(const Record &record) const
{
    if (severity(record.type) >= severity(_options.minimumLevel)) {
        return true;
    }
    if (record.type != QtInfoMsg) {
        return false;
    }
    return std::any_of(_options.infoCategories.cbegin(), _options.infoCategories.cend(), [&record](const QString &prefix) {
        return record.category == prefix || (record.category.startsWith(prefix) && record.category.at(prefix.size()) == u'.');
    });
}

bool StructuredLogSink::passRepeatLimitNoLock(const Record &record, const qint64 nowMs)
{
    const auto location = record.file.isEmpty() ? record.message.left(80) : QString(record.file + u':' + QString::number(record.line));
    const auto key = QString(record.category + u'|' + location);
    auto &state = _repeats[key];
    if (nowMs - state.windowStartMs >= _options.repeatWindowMs) {
        if (state.suppressed > 0) {
            writeSuppressionSummaryNoLock(state);
        }
        state.windowStartMs = nowMs;
        state.count = 0;
        state.suppressed = 0;
    }

    ++state.count;
    if (state.count > _options.maxRepeatsPerWindow) {
        ++state.suppressed;
        state.lastRecord = record;
        return false;
    }
    return true;
}

void StructuredLogSink::writeSuppressionSummaryNoLock(const RepeatState &state)
{
    auto summary = state.lastRecord;
    summary.timestamp = QDateTime::currentDateTimeUtc();
    summary.message = u"[%1 similar messages from this location suppressed within %2 s; last one follows] %3"_s.arg(state.suppressed)
                          .arg(_options.repeatWindowMs / 1000)
                          .arg(state.lastRecord.message);
    writeLineNoLock(formatRecord(summary), summary.type);
}

void StructuredLogSink::writeLineNoLock(const QByteArray &line, const QtMsgType type)
{
    const auto isCritical = severity(type) >= severity(QtCriticalMsg);
    if (_sessionLimitReached && !isCritical) {
        return;
    }
    if (!_sessionLimitReached && _sessionBytes + line.size() > _options.maxSessionBytes) {
        _sessionLimitReached = true;
        auto notice = Record{};
        notice.timestamp = QDateTime::currentDateTimeUtc();
        notice.type = QtWarningMsg;
        notice.category = QString::fromLatin1(sessionCategory);
        notice.message =
            u"Session log reached its limit of %1 MB; only critical messages are written from now on"_s.arg(_options.maxSessionBytes / (1024 * 1024));
        notice.sessionId = _options.sessionId;
        const auto noticeLine = formatRecord(notice);
        appendNoLock(noticeLine, true);
        if (!isCritical) {
            return;
        }
    }
    appendNoLock(line, severity(type) >= severity(QtWarningMsg));
}

void StructuredLogSink::appendNoLock(const QByteArray &line, const bool flush)
{
    if (_file && _fileBytes + line.size() > _options.maxFileBytes) {
        openNextFileNoLock();
    }
    if (!_file) {
        return;
    }
    _file->write(line);
    _fileBytes += line.size();
    _sessionBytes += line.size();
    if (flush) {
        _file->flush();
    }
}

void StructuredLogSink::rememberNoLock(const QByteArray &line)
{
    if (_options.recentCapacity <= 0) {
        return;
    }
    if (_recent.size() < _options.recentCapacity) {
        _recent.append(line);
    } else {
        _recent[_recentNext] = line;
    }
    _recentNext = (_recentNext + 1) % _options.recentCapacity;
}

bool StructuredLogSink::openNextFileNoLock()
{
    if (_file) {
        _file->flush();
        _file.reset();
    }

    auto baseName = filePrefixForSession(_options.sessionId);
    if (_fileIndex > 0) {
        baseName += u"-%1"_s.arg(_fileIndex);
    }
    ++_fileIndex;

    auto file = std::make_unique<QFile>(QDir(_options.directory).filePath(baseName + QString::fromLatin1(fileSuffix)));
    if (!file->open(QIODevice::WriteOnly | QIODevice::Append)) {
        return false;
    }
    file->write(formatSessionRecord(_options.sessionId, QDateTime::currentDateTimeUtc()));
    file->flush();
    _fileBytes = file->size();
    _file = std::move(file);
    return true;
}

void StructuredLogSink::removeOldFilesNoLock()
{
    const auto directory = QDir(_options.directory);
    const auto pattern = QString(u"structured-*"_s + QString::fromLatin1(fileSuffix));
    // Newest first. Room is left for the file this session is about to create.
    const auto files = directory.entryInfoList({pattern}, QDir::Files, QDir::Time);
    auto keptBytes = qint64{0};
    auto keptFiles = 0;
    auto removeRest = false;
    for (const auto &file : files) {
        removeRest = removeRest || keptFiles + 1 >= _options.maxFiles || keptBytes + file.size() + _options.maxFileBytes > _options.maxDirectoryBytes;
        if (removeRest) {
            QFile::remove(file.absoluteFilePath());
            continue;
        }
        keptBytes += file.size();
        ++keptFiles;
    }
}

}
