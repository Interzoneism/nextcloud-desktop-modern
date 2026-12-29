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
| `src/gui/systray.cpp` | Includes `modern/tray/traypopupcontroller.h`; `showTrayPopup()` and `hideWindow()` use `Modern::TrayPopupController` on Windows and Linux, where upstream opens the Settings window; `showActivitiesWindow()` loads `modern/qml/ActivitiesWindow.qml` and passes the controller | Opens the modern tray popup on a tray icon click (macOS keeps its native popup) and the modern Activity window |
| `src/libsync/capabilities.h`, `.cpp` | New public `Capabilities::serverLogo()` (the theming `logo` URL), tested in `test/testcapabilities.cpp` | The popup header shows the server's logo; a plain accessor that could go upstream |
| `src/gui/accountsettings.cpp` | Includes `modern/theme/modernfolderstatusdelegate.h`; the folder list uses `Modern::ModernFolderStatusDelegate` instead of `FolderStatusDelegate` | Draws the account folder list rows, messages and the add button in the modern style while keeping the upstream geometry and click handling |
| `src/gui/settingsdialog.cpp` | Includes `modern/theme/settingsstyle.h`; `customizeStyle()` ends with `Modern::SettingsStyle::apply(this)` | Gives the Settings window the modern colors, cards, font and icons |
| `test/testsettingsdialog.cpp` | Under `NC_MODERN_UI` (set by `test/modern/CMakeLists.txt`), the panel color tests expect the modern card and window colors | The modern style replaces the upstream panel colors on purpose |
| `NEXTCLOUD.cmake`, `test/testupdater.cpp` | `APPLICATION_UPDATE_URL` defaults to `https://./`, which turns the in-app updater off and hides its settings | The official update server would offer the official client, which is not this build |
| `test/CMakeLists.txt` | `add_subdirectory(modern)` when `NC_MODERN_UI` is on | Builds the module's tests |
| `src/gui/folder.cpp` | `slotAboutToRemoveAllFiles()` calls `Modern::DeletionConfirmation::describe()` | The deletion prompt lists the affected items and says they go to the Recycle Bin |
| `src/gui/advancedsettings.cpp` | `updateMoveFilesToTrashVfsWarningVisibility()` hides the "move to trash" row | Sync always uses the Recycle Bin, so the switch has no effect |
| `test/testsettingsdialog.cpp` | `moveFilesToTrashVfsWarningVisibility()` checks the row is hidden | Follows the hidden switch |

## Upload status (not guarded by `NC_MODERN_UI`)

| File | Change | Why |
|------|--------|-----|
| `src/libsync/uploadprogress.h` (new), `src/libsync/syncfileitem.h` | `SyncFileItem::_uploadProgress` holds the current step of an upload | The popup tells which step a file is in |
| `src/libsync/propagateupload.{h,cpp}`, `propagateuploadng.cpp` | Set the step and report progress when it changes | Waiting for the server is visible although no bytes move |

## Sync safety (not guarded by `NC_MODERN_UI`)

The sync engine never deletes local data permanently and never removes a file it did not sync. These changes live in `src/libsync` and are unconditional.

| File | Change | Why |
|------|--------|-----|
| `src/libsync/localdeletion.{h,cpp}` (new) | Recycle Bin with a no-permanent-delete guard, backup-folder fallback, folder removal plan | Every local removal can be undone |
| `src/libsync/syncactionlog.{h,cpp}` (new) | `sync-actions.jsonl` audit log | Records every removal, kept item and deletion prompt |
| `src/libsync/propagatorjobs.{h,cpp}` | `PropagateLocalRemove` rewritten on top of `LocalDeletion`; `PropagateLocalMkdir` preserves a file it replaces | Keeps changed and never-synced items; nothing is deleted outright |
| `src/libsync/owncloudpropagator.{h,cpp}` | `adjustDeletedFoldersWithNewChildren()` covers files and moves, is public; disposable-item check; client trash-bin plumbing removed | A folder removed on the server is uploaded again when it holds local changes |
| `src/libsync/discovery.{h,cpp}` | New local items inside a folder removed on the server are uploaded, not removed; `isReplacedLocalFile()` | Upstream deleted such files; a replaced file with equal name, size and time was deleted too |
| `src/libsync/deletionverifier.{h,cpp}` (new) | Reads the server trash bin and judges each item the server no longer has | Only a deletion a person made is mirrored |
| `src/libsync/syncengine.{h,cpp}` | Disposable check from `ExcludedFiles`; folder adjustment before counting deletions; trash-bin check before propagation (`verifyServerDeletions()`, `applyDeletionVerdicts()`); prompt logged | A file the server lost without anyone deleting it is kept and uploaded again |
| `src/libsync/propagateremotedelete.cpp` | Logs server deletions | Audit log |
| `src/libsync/syncoptions.h`, `syncfileitem.h`, `src/gui/folder.cpp` | `_moveFilesToTrash` and `MoveToClientTrashBin` removed | Superseded by `LocalDeletion` |
| `test/syncenginetestutils.{h,cpp}` | FakeFolder uses a temporary backup folder and no Recycle Bin; `FakePayloadReply::_httpStatusCode` | Tests never touch the real Recycle Bin; fake trash-bin listings |
| `test/CMakeLists.txt` | Defines `NC_MODERN_UI` for tests when the option is on | Tests of hooked upstream code check the modern behaviour |
| `test/testsyncengine.cpp`, `testsynccfapi.cpp`, `testsyncdelete.cpp`, `testpermissions.cpp` | Expect kept files; toggle `LocalDeletion::setRecycleBinEnabled()` | Follow the new behavior |


`REUSE.toml` has an annotation for the Fluent UI icons in `src/gui/modern/icons/`.

Workflows added by the fork: `.github/workflows/modern-windows-build.yml`. `windows-build-and-test.yml` keeps the end of a failed test's output (`--test-output-truncation head`).
