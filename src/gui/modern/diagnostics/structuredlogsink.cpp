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

StructuredLogSink::StructuredLogSink(Options options)
    : _options(std::move(options))
{
    QDir().mkpath(_options.directory);
    QMutexLocker lock(&_mutex);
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
    flush();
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
    if (severity(type) < severity(_options.minimumLevel)) {
        return;
    }

    Record record;
    record.timestamp = QDateTime::currentDateTimeUtc();
    record.type = type;
    record.category = QString::fromLatin1(context.category ? context.category : "default");
    record.message = message;
    record.file = QString::fromUtf8(context.file);
    record.line = context.line;
    record.function = QString::fromUtf8(context.function);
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
    {
        QMutexLocker lock(&_mutex);
        if (_file && _fileBytes + line.size() > _options.maxFileBytes) {
            openNextFileNoLock();
        }
        if (_file) {
            _file->write(line);
            _fileBytes += line.size();
            if (severity(record.type) >= severity(QtWarningMsg)) {
                _file->flush();
            }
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
    if (!record.function.isEmpty()) {
        object.insert(u"fn"_s, record.function);
    }
    return QJsonDocument(object).toJson(QJsonDocument::Compact) + '\n';
}

QByteArray StructuredLogSink::formatSessionRecord(const QString &sessionId, const QDateTime &timestamp)
{
    QJsonObject object{
        {u"ts"_s, timestamp.toUTC().toString(Qt::ISODateWithMs)},
        {u"lvl"_s, u"info"_s},
        {u"cat"_s, u"nextcloud.modern.session"_s},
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
    const auto sessionRecord = formatSessionRecord(_options.sessionId, QDateTime::currentDateTimeUtc());
    file->write(sessionRecord);
    file->flush();
    _fileBytes = file->size();
    _file = std::move(file);
    return true;
}

void StructuredLogSink::removeOldFilesNoLock()
{
    const auto directory = QDir(_options.directory);
    const auto pattern = u"structured-*"_s + QString::fromLatin1(fileSuffix);
    // Newest first, so the first maxFiles entries are kept.
    const auto files = directory.entryInfoList({pattern}, QDir::Files, QDir::Time);
    for (auto i = qMax(0, _options.maxFiles - 1); i < files.size(); ++i) {
        QFile::remove(files.at(i).absoluteFilePath());
    }
}

}
