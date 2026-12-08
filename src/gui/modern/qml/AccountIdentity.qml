/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

import "."

// Avatar with a sync state dot, next to the server logo and the server address.
// Hovering the avatar shows the user's name.
RowLayout {
    id: root

    property string displayName: ""
    property url avatarSource
    property string server: ""
    property url logo
    property bool hasServerLogo: false
    property color brandColor: ModernStyle.accent
    property string syncState: "ok"
    property bool showSyncState: true

    spacing: ModernStyle.space3

    Item {
        id: avatar
        objectName: "modernAccountAvatar"
        Layout.preferredWidth: ModernStyle.avatarSize
        Layout.preferredHeight: ModernStyle.avatarSize

        Accessible.role: Accessible.Graphic
        Accessible.name: root.displayName

        Rectangle {
            anchors.fill: parent
            radius: width / 2
            color: ModernStyle.accentSoft

            ModernLabel {
                anchors.centerIn: parent
                text: root.initials(root.displayName)
                color: ModernStyle.accentText
                font.pixelSize: ModernStyle.titleSize
                font.weight: Font.DemiBold
                visible: avatarImage.status !== Image.Ready
            }

            Image {
                id: avatarImage
                anchors.fill: parent
                source: root.avatarSource
                sourceSize.width: ModernStyle.avatarSize
                sourceSize.height: ModernStyle.avatarSize
                fillMode: Image.PreserveAspectCrop
                visible: status === Image.Ready
            }
        }

        StatusDot {
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.rightMargin: -ModernStyle.statusDotRing
            anchors.bottomMargin: -ModernStyle.statusDotRing
            state: root.syncState
            visible: root.showSyncState
        }

        HoverHandler {
            id: avatarHover
        }

        ToolTip.visible: avatarHover.hovered && root.displayName !== ""
        ToolTip.text: root.displayName
        ToolTip.delay: Qt.styleHints.mousePressAndHoldInterval
    }

    ColumnLayout {
        Layout.fillWidth: true
        spacing: ModernStyle.space1

        ServerLogo {
            objectName: "modernServerLogo"
            Layout.maximumWidth: parent.width
            source: root.logo
            brandColor: root.brandColor
            drawnOnBrandColor: root.hasServerLogo
            fallbackText: root.displayName
        }

        ModernLabel {
            objectName: "modernServerAddress"
            Layout.fillWidth: true
            text: root.server
            color: ModernStyle.textSecondary
            font.pixelSize: ModernStyle.smallSize
            elide: Text.ElideRight
        }
    }

    // Up to two initials from a display name, shown until the avatar image has loaded.
    function initials(name) {
        const words = (name ?? "").trim().split(/\s+/).filter(word => word !== "")
        if (words.length === 0) {
            return ""
        }
        const first = words[0].charAt(0)
        const last = words.length > 1 ? words[words.length - 1].charAt(0) : ""
        return (first + last).toUpperCase()
    }
}
