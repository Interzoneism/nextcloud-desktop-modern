/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

import "."

// Segment of the Recent / Notifications switch, with an optional counter pill.
TabButton {
    id: root

    property int counter: 0

    implicitHeight: ModernStyle.segmentedHeight - 2 * ModernStyle.space1
    hoverEnabled: true

    background: Rectangle {
        radius: ModernStyle.radiusSmall
        color: root.checked ? ModernStyle.surfaceRaised : root.hovered ? ModernStyle.pressed : "transparent"
        border.color: root.checked && !ModernStyle.dark ? ModernStyle.border : "transparent"
        border.width: 1

        Behavior on color {
            ColorAnimation {
                duration: 120
            }
        }
    }

    contentItem: Item {
        implicitWidth: row.implicitWidth
        implicitHeight: row.implicitHeight

        RowLayout {
            id: row
            anchors.centerIn: parent
            spacing: ModernStyle.space2

            ModernLabel {
                text: root.text
                color: root.checked ? ModernStyle.textPrimary : ModernStyle.textSecondary
                font.weight: root.checked ? Font.DemiBold : Font.Normal
            }

            Rectangle {
                Layout.preferredHeight: ModernStyle.badgeSize
                Layout.preferredWidth: Math.max(ModernStyle.badgeSize, counterLabel.implicitWidth + 2 * ModernStyle.space1 + 2)
                radius: height / 2
                color: ModernStyle.accent
                visible: root.counter > 0

                ModernLabel {
                    id: counterLabel
                    anchors.centerIn: parent
                    text: root.counter > 99 ? "99+" : root.counter
                    color: ModernStyle.textOnAccent
                    font.pixelSize: ModernStyle.smallSize
                    font.weight: Font.DemiBold
                }
            }
        }
    }
}
