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

## Tray popup (`tray/`, `qml/`)

A left click on the tray icon opens a frameless popup next to the icon instead of the upstream menu
(Windows and Linux; macOS keeps its native popup). It shows:

- the account avatar (hover for the user name) next to the server's theming logo on its brand color, with the
  server address below, and buttons to open the local folder and the web interface,
- the overall sync state with progress and pause or resume,
- a banner when the account needs attention (sync errors, conflicts, terms of service),
- a **Recent** tab with the latest file changes and a **Notifications** tab with server notifications; both are
  fetched when the popup opens, and a right click on a row offers Open, Show in File Explorer and Open in browser
  where the file exists locally or has a web link,
- a cog menu with Settings, all activity, the log folder, Help and Quit.

`TrayPopupController` owns the window and its actions; `TrayPopupGeometry` places it on the taskbar side
of the icon. The popup closes when it loses focus or on Escape.

## Activity window (`qml/ActivitiesWindow.qml`)

"View all activity" opens a window in the same design: account header, sync status card, filter chips
(All, Files, Notifications, Problems) and the full activity list with action buttons, dismiss and the same
right-click menu as the popup. It replaces the upstream window through the hook in `Systray::showActivitiesWindow()`
and receives the same initial properties plus the `TrayPopupController`.

## Look and feel (`theme/`, `qml/ModernStyle.qml`, `icons/`)

The popup and the Settings window share one design: neutral surfaces, rounded cards, a 4 px spacing grid,
Segoe UI Variable on Windows and the [Fluent UI System Icons](https://github.com/microsoft/fluentui-system-icons)
(MIT). The accent color is the server's theme color in the popup and the Nextcloud blue in Settings.

- `qml/ModernStyle.qml` holds the design tokens (light and dark palette, type scale, spacing, radii) and picks the
  file-type tile and change badge of a Recent row from the file name.
- `icons/` holds the monochrome icons. QML draws them in any color through
  `image://modern-icon/<name>/<color>` (`ModernIconProvider`); C++ uses `ModernIconProvider::renderIcon()`.
- `theme/settingsstyle.cpp` restyles the upstream Settings window from `SettingsDialog::customizeStyle()`:
  stylesheet, font, navigation and shortcut icons, and the inputs (text fields, spin boxes, dropdowns, check
  boxes, radio buttons) including the Connection settings dialog. Stylesheets can only draw images from files,
  so the arrow and checkmark images are rendered in the palette colors into a temporary folder.
  Its palette mirrors `ModernStyle.qml`.
- `theme/dialogstyle.cpp` gives every other dialog (conflicts, ignored files, SSL errors, message boxes) the same
  buttons, inputs and tables. An application event filter applies it when a dialog is shown, so no dialog needs
  its own hook; the Settings dialog styles itself and is skipped.
- `theme/modernfolderstatusdelegate.cpp` draws the account folder list (rows, progress, conflict and error
  boxes, the add button) through `theme/folderrowpainter.cpp`. It keeps the upstream row heights and button
  positions, so `AccountSettings` click handling is unchanged.

To add an icon, copy the 20 px (or 16 px for badges) SVG from `@fluentui/svg-icons` into `icons/` under a
descriptive name and list it in `modern.qrc`.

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
