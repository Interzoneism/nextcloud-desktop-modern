/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

import QtQuick
import QtQuick.Controls.Basic

import "."

// Rounded drop-down menu in the modern style.
Menu {
    id: root

    padding: ModernStyle.space1

    background: Rectangle {
        implicitWidth: ModernStyle.menuWidth
        radius: ModernStyle.radius
        color: ModernStyle.surfaceRaised
        border.color: ModernStyle.border
        border.width: 1
    }
}
