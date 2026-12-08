/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

import QtQuick
import QtQuick.Controls.Basic

import "."

// Rounded toggle used to filter a list.
AbstractButton {
    id: root

    checkable: true
    hoverEnabled: true
    implicitHeight: ModernStyle.iconButtonSize - ModernStyle.space1
    implicitWidth: label.implicitWidth + 2 * ModernStyle.space3

    Accessible.role: Accessible.RadioButton
    Accessible.name: text

    background: Rectangle {
        radius: height / 2
        color: root.checked ? ModernStyle.accentSoft : root.hovered ? ModernStyle.hover : "transparent"
        border.color: root.checked ? "transparent" : ModernStyle.border
        border.width: 1
    }

    contentItem: ModernLabel {
        id: label
        text: root.text
        color: root.checked ? ModernStyle.accentText : ModernStyle.textSecondary
        font.pixelSize: ModernStyle.captionSize
        font.weight: root.checked ? Font.DemiBold : Font.Normal
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
    }
}
