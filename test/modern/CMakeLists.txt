# SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
# SPDX-License-Identifier: GPL-2.0-or-later

nextcloud_add_test(ModernStructuredLogSink)
nextcloud_add_test(ModernCrashReport)
nextcloud_add_test(ModernTrayPopupGeometry)
nextcloud_add_test(ModernTrayPopup)
nextcloud_add_test(ModernTransferListModel)
nextcloud_add_test(ModernIconProvider)
nextcloud_add_test(ModernSettingsStyle)

# The upstream settings dialog test checks the colors that the modern style changes.
target_compile_definitions(SettingsDialogTest PRIVATE NC_MODERN_UI)
