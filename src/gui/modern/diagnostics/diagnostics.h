/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#pragma once

#include <QString>

namespace OCC::Modern
{

/**
 * @brief Entry points that wire the structured log and the crash handler into the application.
 *
 * The diagnostics folder defaults to `<GenericDataLocation>/<APPLICATION_NAME>/diagnostics`
 * (`%LOCALAPPDATA%\Nextcloud\diagnostics` on Windows) and can be overridden with the
 * environment variable `NC_DIAGNOSTICS_DIR`. It also holds `sync-actions.jsonl`, the record of
 * every item a sync removed (see SyncActionLog). Items the Recycle Bin refuses are kept next to
 * it in `deleted-by-sync`.
 */
class Diagnostics
{
public:
    /** @brief Starts the structured log and installs the crash handler. Call first in main(). */
    static void installEarly();

    /** @brief Generates reports for crashes of earlier sessions and tells the user about them. Call once the tray exists. */
    static void onApplicationStarted();

    [[nodiscard]] static QString rootDirectory();
    [[nodiscard]] static QString logDirectory();
    [[nodiscard]] static QString crashDirectory();

    /** @brief A session id such as `20261206-134318-4242`: UTC start time and process id. */
    [[nodiscard]] static QString newSessionId();
};

}
