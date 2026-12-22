/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

import QtQuick

import "."

// Rounded tile with a colored file-type icon and an optional badge for what happened to the file.
Item {
    id: root

    property string fileName: ""
    property string systemIconName: ""

    readonly property var kind: ModernStyle.fileKind(fileName, systemIconName)
    readonly property var badge: ModernStyle.changeBadge(systemIconName)

    implicitWidth: ModernStyle.fileTileSize
    implicitHeight: ModernStyle.fileTileSize

    Rectangle {
        anchors.fill: parent
        radius: ModernStyle.radius
        color: ModernStyle.alpha(root.kind.hue, ModernStyle.dark ? 0.22 : 0.12)

        ModernIcon {
            anchors.centerIn: parent
            name: root.kind.icon
            color: ModernStyle.dark ? Qt.lighter(root.kind.hue, 1.3) : root.kind.hue
        }
    }

    Rectangle {
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.rightMargin: -ModernStyle.space1
        anchors.bottomMargin: -ModernStyle.space1
        width: ModernStyle.badgeSize + 2 * ModernStyle.statusDotRing
        height: width
        radius: width / 2
        color: ModernStyle.windowBackground
        visible: root.badge !== null

        ModernIcon {
            anchors.centerIn: parent
            name: root.badge ? root.badge.icon : ""
            size: ModernStyle.badgeSize - ModernStyle.space1
            color: root.badge ? root.badge.color : "transparent"
        }
    }
}
