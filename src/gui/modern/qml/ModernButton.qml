/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

import QtQuick
import QtQuick.Controls.Basic

import "."

// Compact button: filled with the accent color when primary, outlined otherwise.
Button {
    id: root

    property bool primary: false

    font.family: ModernStyle.fontFamily
    font.pixelSize: ModernStyle.captionSize
    font.weight: Font.DemiBold
    horizontalPadding: ModernStyle.space3
    verticalPadding: ModernStyle.space1 + 1
    hoverEnabled: true

    background: Rectangle {
        radius: ModernStyle.radiusSmall
        color: root.primary
               ? (root.down ? Qt.darker(ModernStyle.accent, 1.15) : root.hovered ? Qt.lighter(ModernStyle.accent, 1.1) : ModernStyle.accent)
               : (root.down ? ModernStyle.pressed : root.hovered ? ModernStyle.hover : ModernStyle.surfaceRaised)
        border.color: root.primary ? "transparent" : ModernStyle.border
        border.width: 1
    }

    contentItem: ModernLabel {
        text: root.text
        font: root.font
        color: root.primary ? ModernStyle.textOnAccent : ModernStyle.textPrimary
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
    }
}
