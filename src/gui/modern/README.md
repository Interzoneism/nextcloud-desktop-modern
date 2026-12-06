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
| `logs/structured-<session>.jsonl` | One JSON object per log line (info and above), secrets redacted. The first line of each file describes the session (version, OS, Qt). |
| `crashes/<session>/` | Written when the client crashes: `minidump.dmp` (Windows), `crash.txt` (exception and stack trace), and `crash-report.md`. |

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
| `file`, `line`, `fn` | Source location, when the build provides it |
| `thr` | Thread id |
| `session` | Session id, also used in the file name and the crash folder name |
