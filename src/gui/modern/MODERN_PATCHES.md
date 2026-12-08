<!--
  - SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
  - SPDX-License-Identifier: GPL-2.0-or-later
-->
# Changes to upstream files

Every change this fork makes outside `src/gui/modern/`, `test/modern/` and its own workflows is listed here.
When merging `upstream/master`, these are the only places expected to conflict.
Each hook is guarded by `NC_MODERN_UI` where it is C++ code.

| File | Change | Why |
|------|--------|-----|
| `src/gui/CMakeLists.txt` | `include(modern/CMakeLists.txt)` after the assistant include | Builds the module into `nextcloudCore` |
| `src/gui/main.cpp` | Calls `Modern::Diagnostics::installEarly()` at the start of `runApplication()`, `Modern::DialogStyle::install(&app)` right after the application is created, and `Modern::Diagnostics::onApplicationStarted()` before `app.exec()` | Installs the structured log and crash handler as early as possible; reports a previous crash; styles every dialog (conflicts, ignored files, message boxes) in the modern design when it is shown |
| `src/gui/systray.cpp` | Includes `modern/tray/traypopupcontroller.h`; `showTrayPopup()` and `hideWindow()` use `Modern::TrayPopupController` instead of `showQtTrayPopup()`/`hideQtTrayPopup()` on Windows and Linux; `showActivitiesWindow()` loads `modern/qml/ActivitiesWindow.qml` and passes the controller | Opens the modern tray popup on a tray icon click (macOS keeps its native popup) and the modern Activity window |
| `src/libsync/capabilities.h`, `.cpp` | New public `Capabilities::serverLogo()` (the theming `logo` URL), tested in `test/testcapabilities.cpp` | The popup header shows the server's logo; a plain accessor that could go upstream |
| `src/gui/accountsettings.cpp` | Includes `modern/theme/modernfolderstatusdelegate.h`; the folder list uses `Modern::ModernFolderStatusDelegate` instead of `FolderStatusDelegate` | Draws the account folder list rows, messages and the add button in the modern style while keeping the upstream geometry and click handling |
| `src/gui/settingsdialog.cpp` | Includes `modern/theme/settingsstyle.h`; `customizeStyle()` ends with `Modern::SettingsStyle::apply(this)` | Gives the Settings window the modern colors, cards, font and icons |
| `test/testsettingsdialog.cpp` | Under `NC_MODERN_UI` (set by `test/modern/CMakeLists.txt`), the panel color tests expect the modern card and window colors | The modern style replaces the upstream panel colors on purpose |
| `test/CMakeLists.txt` | `add_subdirectory(modern)` when `NC_MODERN_UI` is on | Builds the module's tests |

`REUSE.toml` has an annotation for the Fluent UI icons in `src/gui/modern/icons/`.

Workflows added by the fork: `.github/workflows/modern-windows-build.yml`.
