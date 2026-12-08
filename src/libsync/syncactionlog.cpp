/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "syncactionlog.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QLoggingCategory>
#include <QMutex>
#include <QStandardPaths>

using namespace Qt::StringLiterals;

namespace OCC
{

Q_LOGGING_CATEGORY(lcSyncActionLog, "nextcloud.sync.safety.actionlog", QtInfoMsg)

namespace
{

constexpr auto actionLogFileName = "sync-actions.jsonl";
constexpr auto maxFileBytes = qint64{20} * 1024 * 1024;
constexpr auto maxRotatedFiles = 10;

QMutex s_mutex;
QString s_directory;

QString directoryNoLock()
{
    if (s_directory.isEmpty()) {
        return QDir(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)).filePath(u"sync-actions"_s);
    }
    return s_directory;
}

void rotateNoLock(QDir &dir)
{
    dir.remove(u"sync-actions.%1.jsonl"_s.arg(maxRotatedFiles));
    for (auto index = maxRotatedFiles - 1; index >= 1; --index) {
        dir.rename(u"sync-actions.%1.jsonl"_s.arg(index), u"sync-actions.%1.jsonl"_s.arg(index + 1));
    }
    dir.rename(QString::fromLatin1(actionLogFileName), u"sync-actions.1.jsonl"_s);
}

}

void SyncActionLog::setDirectory(const QString &path)
{
    QMutexLocker lock(&s_mutex);
    s_directory = path;
}

QString SyncActionLog::directory()
{
    QMutexLocker lock(&s_mutex);
    return directoryNoLock();
}

QString SyncActionLog::currentFilePath()
{
    return QDir(directory()).filePath(QString::fromLatin1(actionLogFileName));
}

void SyncActionLog::record(const QString &action, const QString &syncFolder, const QString &path, const QJsonObject &details)
{
    auto entry = details;
    entry.insert(u"ts"_s, QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs));
    entry.insert(u"action"_s, action);
    entry.insert(u"folder"_s, QDir::toNativeSeparators(syncFolder));
    entry.insert(u"path"_s, path);
    const auto json = QJsonDocument(entry).toJson(QJsonDocument::Compact);
    const QByteArray line = json + '\n';

    qCInfo(lcSyncActionLog).noquote() << QString::fromUtf8(json);

    QMutexLocker lock(&s_mutex);
    auto dir = QDir(directoryNoLock());
    if (!dir.exists() && !QDir().mkpath(dir.path())) {
        qCWarning(lcSyncActionLog) << "Could not create" << dir.path();
        return;
    }
    if (QFileInfo(dir.filePath(QString::fromLatin1(actionLogFileName))).size() + line.size() > maxFileBytes) {
        rotateNoLock(dir);
    }
    QFile file(dir.filePath(QString::fromLatin1(actionLogFileName)));
    if (!file.open(QIODevice::Append | QIODevice::WriteOnly)) {
        qCWarning(lcSyncActionLog) << "Could not open" << file.fileName() << file.errorString();
        return;
    }
    file.write(line);
}

}
