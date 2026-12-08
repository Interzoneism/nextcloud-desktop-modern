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
| `src/gui/main.cpp` | Calls `Modern::Diagnostics::installEarly()` at the start of `runApplication()` and `Modern::Diagnostics::onApplicationStarted()` before `app.exec()` | Installs the structured log and crash handler as early as possible; reports a previous crash |
| `src/gui/systray.cpp` | Includes `modern/tray/traypopupcontroller.h`; `showTrayPopup()` and `hideWindow()` use `Modern::TrayPopupController` instead of `showQtTrayPopup()`/`hideQtTrayPopup()` on Windows and Linux | Opens the modern tray popup on a tray icon click; macOS keeps its native popup |
| `test/CMakeLists.txt` | `add_subdirectory(modern)` when `NC_MODERN_UI` is on | Builds the module's tests |
| `src/gui/folder.cpp` | `slotAboutToRemoveAllFiles()` calls `Modern::DeletionConfirmation::describe()` | The deletion prompt lists the affected items and says they go to the Recycle Bin |
| `src/gui/advancedsettings.cpp` | `updateMoveFilesToTrashVfsWarningVisibility()` hides the "move to trash" row | Sync always uses the Recycle Bin, so the switch has no effect |
| `test/testsettingsdialog.cpp` | `moveFilesToTrashVfsWarningVisibility()` checks the row is hidden | Follows the hidden switch |

## Sync safety (not guarded by `NC_MODERN_UI`)

The sync engine never deletes local data permanently and never removes a file it did not sync. These changes live in `src/libsync` and are unconditional.

| File | Change | Why |
|------|--------|-----|
| `src/libsync/localdeletion.{h,cpp}` (new) | Recycle Bin with a no-permanent-delete guard, backup-folder fallback, folder removal plan | Every local removal can be undone |
| `src/libsync/syncactionlog.{h,cpp}` (new) | `sync-actions.jsonl` audit log | Records every removal, kept item and deletion prompt |
| `src/libsync/propagatorjobs.{h,cpp}` | `PropagateLocalRemove` rewritten on top of `LocalDeletion`; `PropagateLocalMkdir` preserves a file it replaces | Keeps changed and never-synced items; nothing is deleted outright |
| `src/libsync/owncloudpropagator.{h,cpp}` | `adjustDeletedFoldersWithNewChildren()` covers files and moves, is public; disposable-item check; client trash-bin plumbing removed | A folder removed on the server is uploaded again when it holds local changes |
| `src/libsync/discovery.{h,cpp}` | New local items inside a folder removed on the server are uploaded, not removed; `isReplacedLocalFile()` | Upstream deleted such files; a replaced file with equal name, size and time was deleted too |
| `src/libsync/syncengine.{h,cpp}` | Disposable check from `ExcludedFiles`; folder adjustment before counting deletions; `itemsToRemove()`; prompt logged | Accurate deletion prompt |
| `src/libsync/propagateremotedelete.cpp` | Logs server deletions | Audit log |
| `src/libsync/configfile.cpp` | Deletion prompt on by default, threshold 10 | Ask before many removals |
| `src/libsync/syncoptions.h`, `syncfileitem.h`, `src/gui/folder.cpp` | `_moveFilesToTrash` and `MoveToClientTrashBin` removed | Superseded by `LocalDeletion` |
| `test/syncenginetestutils.{h,cpp}` | FakeFolder uses a temporary backup folder, no Recycle Bin, no deletion prompt | Tests never touch the real Recycle Bin |
| `test/testsyncengine.cpp`, `testsynccfapi.cpp`, `testsyncdelete.cpp`, `testpermissions.cpp` | Expect kept files; toggle `LocalDeletion::setRecycleBinEnabled()` | Follow the new behavior |


Workflows added by the fork: `.github/workflows/modern-windows-build.yml`.
