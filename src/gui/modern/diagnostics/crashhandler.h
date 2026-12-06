/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#pragma once

#include <QString>

namespace OCC::Modern::CrashHandler
{

/** @brief Called from the crashing thread before any file is written. Must not allocate or lock. */
using PreCrashCallback = void (*)();

/**
 * @brief Installs process-wide handlers for fatal exceptions and signals.
 *
 * On a crash, the folder `<crashRoot>/<sessionId>/` receives `crash.txt` (exception and
 * stack trace) and, on Windows, `minidump.dmp`. Everything that is needed at crash time is
 * prepared here, because the handler itself must avoid allocations.
 */
void install(const QString &crashRoot, const QString &sessionId, PreCrashCallback preCrashCallback);

/** @brief Name of the text file written for every crash. */
inline constexpr auto crashTextFileName = "crash.txt";

/** @brief Name of the minidump written on Windows. */
inline constexpr auto minidumpFileName = "minidump.dmp";

}
