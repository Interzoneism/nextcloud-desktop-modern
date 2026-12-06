/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "crashhandler.h"

#include <QDir>
#include <QFile>

#include <array>
#include <csignal>
#include <cstdio>
#include <cstring>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#if __has_include(<execinfo.h>)
#include <execinfo.h>
#define NC_HAVE_EXECINFO 1
#endif

namespace OCC::Modern::CrashHandler
{

namespace
{

constexpr auto pathCapacity = 4096;
constexpr auto maxStackFrames = 96;
constexpr std::array fatalSignals{SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT};

char s_crashDir[pathCapacity] = {};
char s_crashTextPath[pathCapacity] = {};
char s_sessionId[128] = {};
PreCrashCallback s_preCrashCallback = nullptr;
volatile sig_atomic_t s_isHandlingCrash = 0;

const char *signalName(const int signalNumber)
{
    switch (signalNumber) {
    case SIGSEGV:
        return "SIGSEGV";
    case SIGBUS:
        return "SIGBUS";
    case SIGILL:
        return "SIGILL";
    case SIGFPE:
        return "SIGFPE";
    case SIGABRT:
        return "SIGABRT";
    default:
        return "unknown signal";
    }
}

void writeString(const int fd, const char *text)
{
    if (write(fd, text, strlen(text)) < 0) {
        return;
    }
}

void signalHandler(const int signalNumber)
{
    if (s_isHandlingCrash == 0) {
        s_isHandlingCrash = 1;
        if (s_preCrashCallback) {
            s_preCrashCallback();
        }

        mkdir(s_crashDir, 0700);
        const auto fd = open(s_crashTextPath, O_WRONLY | O_CREAT | O_TRUNC, 0600);
        if (fd >= 0) {
            char line[256];
            snprintf(line,
                     sizeof(line),
                     "session: %s\nprocess_id: %d\nexception: %s (%d)\nminidump: not written\n",
                     s_sessionId,
                     static_cast<int>(getpid()),
                     signalName(signalNumber),
                     signalNumber);
            writeString(fd, line);
#ifdef NC_HAVE_EXECINFO
            writeString(fd, "stack:\n");
            void *frames[maxStackFrames];
            const auto frameCount = backtrace(frames, maxStackFrames);
            backtrace_symbols_fd(frames, frameCount, fd);
#endif
            close(fd);
        }
    }

    signal(signalNumber, SIG_DFL);
    raise(signalNumber);
}

}

void install(const QString &crashRoot, const QString &sessionId, PreCrashCallback preCrashCallback)
{
    QDir().mkpath(crashRoot);
    const auto crashDir = QDir(crashRoot).filePath(sessionId);
    qstrncpy(s_crashDir, QFile::encodeName(crashDir).constData(), sizeof(s_crashDir));
    qstrncpy(s_crashTextPath, QFile::encodeName(QDir(crashDir).filePath(QString::fromLatin1(crashTextFileName))).constData(), sizeof(s_crashTextPath));
    qstrncpy(s_sessionId, sessionId.toLatin1().constData(), sizeof(s_sessionId));
    s_preCrashCallback = preCrashCallback;

#ifdef NC_HAVE_EXECINFO
    // The first call loads libgcc, which is not async-signal-safe; do it while the process is healthy.
    void *warmup[1];
    backtrace(warmup, 1);
#endif

    for (const auto signalNumber : fatalSignals) {
        signal(signalNumber, signalHandler);
    }
}

}
