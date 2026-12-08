/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

import QtQuick
import "../../tray"
import "."

// Plain-text label in the modern type scale.
EnforcedPlainTextLabel {
    color: ModernStyle.textPrimary
    font.family: ModernStyle.fontFamily
    font.pixelSize: ModernStyle.bodySize
}
