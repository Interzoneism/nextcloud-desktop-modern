/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

import "."

// Menu entry with a leading icon.
MenuItem {
    id: root

    property string iconName: ""

    implicitHeight: ModernStyle.iconButtonSize + ModernStyle.space1
    horizontalPadding: ModernStyle.space2
    hoverEnabled: true

    background: Rectangle {
        radius: ModernStyle.radiusSmall
        color: root.highlighted || root.hovered ? ModernStyle.hover : "transparent"
    }

    contentItem: RowLayout {
        spacing: ModernStyle.space3

        ModernIcon {
            name: root.iconName
            size: ModernStyle.smallIconSize
            color: root.enabled ? ModernStyle.textSecondary : ModernStyle.textDisabled
            visible: root.iconName !== ""
        }

        ModernLabel {
            Layout.fillWidth: true
            text: root.text
            color: root.enabled ? ModernStyle.textPrimary : ModernStyle.textDisabled
            elide: Text.ElideRight
        }
    }

    indicator: null
    arrow: null
}
