/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

import QtQuick
import QtQuick.Controls.Basic

import Style
import "."

// Square, flat icon button with a tooltip, used in the popup header and sync bar.
AbstractButton {
    id: root

    required property string iconName
    required property string toolTipText

    implicitWidth: ModernStyle.iconButtonSize
    implicitHeight: ModernStyle.iconButtonSize
    hoverEnabled: true
    focusPolicy: Qt.TabFocus

    Accessible.name: toolTipText
    ToolTip.visible: hovered && toolTipText !== ""
    ToolTip.text: toolTipText
    ToolTip.delay: Qt.styleHints.mousePressAndHoldInterval

    background: Rectangle {
        radius: ModernStyle.alertRadius
        color: root.down || root.hovered || root.visualFocus ? Style.listItemHoverBackground : "transparent"
    }

    contentItem: Item {
        Image {
            anchors.centerIn: parent
            width: ModernStyle.iconSize
            height: ModernStyle.iconSize
            sourceSize.width: ModernStyle.iconSize
            sourceSize.height: ModernStyle.iconSize
            source: ModernStyle.iconSource(root.iconName, Style.wizardPrimaryText)
            opacity: root.enabled ? 1 : 0.4
        }
    }
}
