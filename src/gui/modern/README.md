<!--
  - SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
  - SPDX-License-Identifier: GPL-2.0-or-later
-->
# Nextcloud Modern module

Everything specific to this fork lives here, so upstream `nextcloud/desktop` can be merged with few conflicts.
The module is built when the CMake option `NC_MODERN_UI` is on (the default). Upstream files are only touched
through the small hooks listed in [MODERN_PATCHES.md](MODERN_PATCHES.md).

## Test builds

Every pushed branch is built by `.github/workflows/modern-windows-build.yml`. The workflow run's artifact
contains an NSIS installer that installs to `C:\Program Files\Nextcloud Modern\` with its own Start menu entry
and uninstall entry, next to (not over) the official client. The program itself is `bin\nextcloud.exe` in that
folder. Both clients share the same account settings, so quit the official client before starting this one.

## Diagnostics (`diagnostics/`)

All diagnostics are written below `%LOCALAPPDATA%\Nextcloud\diagnostics\` on Windows
(`~/.local/share/Nextcloud/diagnostics/` on Linux, `~/Library/Application Support/Nextcloud/diagnostics/` on macOS).

| Path | Content |
|------|---------|
| `logs/structured-<session>.jsonl` | One JSON object per log line, secrets redacted. The first line of each file describes the session (version, OS, Qt). |
| `crashes/<session>/` | Written when the client crashes: `minidump.dmp` (Windows), `crash.txt` (exception and stack trace), `recent-log.jsonl` (the last 1000 messages from memory, including info messages that were not written to disk) and `crash-report.md`. |

### What gets written

The upstream client logs every folder it visits during discovery at info level, so writing everything would
produce megabytes per minute during a large sync. The structured log therefore keeps the file small:

- Warnings and errors are always written. Info messages are written only for a few low-volume categories
  (application, account, folder manager, updater, network information, connection validation and this module).
  Set `NC_STRUCTURED_LOG_LEVEL=info` (or `debug`) to write every category.
- A source location that logs more than 20 times per minute is suppressed for the rest of that minute.
  The next message from it says how many were suppressed.
- Each file is at most 10 MB. A session stops writing anything below critical after 50 MB.
- At startup, the oldest files are removed until at most 30 files and 200 MB remain.
- The last 1000 messages of every category are kept in memory and saved next to a crash, so crash reports
  still show what happened right before.

`crash-report.md` is generated on the next start. It is a single self-contained file meant to be handed to a
developer or an AI agent: it contains the version, OS, the exception, the stack trace and the last log lines
before the crash.

### JSON log fields

| Field | Meaning |
|-------|---------|
| `ts` | UTC timestamp, ISO 8601 with milliseconds |
| `lvl` | `debug`, `info`, `warning`, `critical`, `fatal` |
| `cat` | Qt logging category, e.g. `nextcloud.sync.propagator` |
| `msg` | Message text with secrets redacted |
| `file`, `line` | Source location relative to the repository, e.g. `src/libsync/discovery.cpp`, when the build provides it |
| `thr` | Thread id |
| `session` | Session id, also used in the file name and the crash folder name |
