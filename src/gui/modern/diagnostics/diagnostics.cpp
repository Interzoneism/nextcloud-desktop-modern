/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "diagnostics.h"

#include "crashhandler.h"
#include "crashreport.h"
#include "localdeletion.h"
#include "logger.h"
#include "structuredlogsink.h"
#include "syncactionlog.h"
#include "systray.h"

#include "config.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QLoggingCategory>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>

using namespace Qt::StringLiterals;

namespace OCC::Modern
{

Q_LOGGING_CATEGORY(lcDiagnostics, "nextcloud.modern.diagnostics", QtInfoMsg)

namespace
{

constexpr auto crashNoticeDelayMs = 5000;

/** Prepared at install time, because the crash callback must not build paths. */
QString s_recentLogPath;

QtMsgType structuredLogLevel()
{
    const auto level = qEnvironmentVariable("NC_STRUCTURED_LOG_LEVEL").toLower();
    if (level == "debug"_L1) {
        return QtDebugMsg;
    }
    if (level == "info"_L1) {
        return QtInfoMsg;
    }
    return QtWarningMsg;
}

}

void Diagnostics::installEarly()
{
    // The upstream logger installs its Qt message handler on first use; it must exist before
    // the structured sink chains itself in front of it.
    OCC::Logger::instance();

    const auto sessionId = newSessionId();
    StructuredLogSink::install({
        .directory = logDirectory(),
        .sessionId = sessionId,
        .minimumLevel = structuredLogLevel(),
        .infoCategories = StructuredLogSink::defaultInfoCategories(),
    });

    s_recentLogPath = QDir(QDir(crashDirectory()).filePath(sessionId)).filePath(QString::fromLatin1(CrashHandler::recentLogFileName));
    CrashHandler::install(crashDirectory(), sessionId, [] {
        if (const auto sink = StructuredLogSink::instance()) {
            sink->tryFlush();
            sink->tryWriteRecentRecords(s_recentLogPath);
        }
    });
    OCC::SyncActionLog::setDirectory(rootDirectory());
    OCC::LocalDeletion::setBackupDirectory(QDir(QFileInfo(rootDirectory()).absolutePath()).filePath(u"deleted-by-sync"_s));
    qCInfo(lcDiagnostics) << "Diagnostics folder:" << rootDirectory() << "session:" << sessionId;
}

void Diagnostics::onApplicationStarted()
{
    const auto reports = CrashReport::generatePendingReports(crashDirectory(), logDirectory());
    if (reports.isEmpty()) {
        return;
    }
    for (const auto &report : reports) {
        qCWarning(lcDiagnostics) << "Crash report written for a previous session:" << report;
    }

    const auto reportFolder = QFileInfo(reports.constLast()).absolutePath();
    QTimer::singleShot(crashNoticeDelayMs, qApp, [reportFolder] {
        const auto systray = Systray::instance();
        if (!systray) {
            return;
        }
        QObject::connect(
            systray,
            &QSystemTrayIcon::messageClicked,
            systray,
            [reportFolder] {
                QDesktopServices::openUrl(QUrl::fromLocalFile(reportFolder));
            },
            Qt::SingleShotConnection);
        //: %1 is the application name, e.g. "Nextcloud"
        systray->showMessage(QCoreApplication::translate("Diagnostics", "%1 closed unexpectedly").arg(QString::fromLatin1(APPLICATION_NAME)),
                             QCoreApplication::translate("Diagnostics", "A crash report was saved. Click to open the folder."),
                             QSystemTrayIcon::Warning);
    });
}

QString Diagnostics::rootDirectory()
{
    const auto overrideDirectory = qEnvironmentVariable("NC_DIAGNOSTICS_DIR");
    if (!overrideDirectory.isEmpty()) {
        return overrideDirectory;
    }
    return QDir(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)).filePath(QString::fromLatin1(APPLICATION_NAME) + u"/diagnostics"_s);
}

QString Diagnostics::logDirectory()
{
    return QDir(rootDirectory()).filePath(u"logs"_s);
}

QString Diagnostics::crashDirectory()
{
    return QDir(rootDirectory()).filePath(u"crashes"_s);
}

QString Diagnostics::newSessionId()
{
    return u"%1-%2"_s.arg(QDateTime::currentDateTimeUtc().toString(u"yyyyMMdd-HHmmss"_s)).arg(QCoreApplication::applicationPid());
}

}
