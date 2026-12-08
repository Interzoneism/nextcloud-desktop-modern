/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

import QtQuick
import QtQuick.Controls.Basic

import "."

// Square, flat icon button with a tooltip, used in the popup header and status card.
AbstractButton {
    id: root

    required property string iconName
    required property string toolTipText
    property color iconColor: ModernStyle.textSecondary

    implicitWidth: ModernStyle.iconButtonSize
    implicitHeight: ModernStyle.iconButtonSize
    hoverEnabled: true
    focusPolicy: Qt.TabFocus

    Accessible.name: toolTipText
    ToolTip.visible: hovered && toolTipText !== ""
    ToolTip.text: toolTipText
    ToolTip.delay: Qt.styleHints.mousePressAndHoldInterval

    background: Rectangle {
        radius: ModernStyle.radius
        color: root.down ? ModernStyle.pressed : root.hovered || root.visualFocus ? ModernStyle.hover : "transparent"
    }

    contentItem: Item {
        ModernIcon {
            anchors.centerIn: parent
            name: root.iconName
            color: root.hovered ? ModernStyle.textPrimary : root.iconColor
            opacity: root.enabled ? 1 : 0.4
        }
    }
}
