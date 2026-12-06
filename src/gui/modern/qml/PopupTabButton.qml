/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

import QtQuick
import QtQuick.Controls.Basic

import Style
import "../../tray"
import "."

// Flat tab with an accent underline when selected and an optional counter.
TabButton {
    id: root

    property int counter: 0

    implicitHeight: ModernStyle.tabBarHeight
    hoverEnabled: true

    background: Rectangle {
        color: root.hovered ? Style.listItemHoverBackground : "transparent"

        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: ModernStyle.tabIndicatorHeight
            color: Style.accentColor
            visible: root.checked
        }
    }

    contentItem: EnforcedPlainTextLabel {
        //: %1 is the tab name, for example "Notifications"; %2 is the number of items in it
        text: root.counter > 0 ? qsTr("%1 (%2)").arg(root.text).arg(root.counter) : root.text
        color: root.checked ? Style.wizardPrimaryText : Style.wizardSecondaryText
        font.pixelSize: ModernStyle.bodyPixelSize
        font.bold: root.checked
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }
}
