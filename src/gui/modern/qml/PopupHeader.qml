/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

import "."

// Account row at the top of the popup: avatar with a status dot, name and server, quick actions and the cog menu.
RowLayout {
    id: root

    required property var controller

    readonly property var user: controller.currentUser

    spacing: ModernStyle.space3

    Item {
        id: avatar
        objectName: "modernPopupAvatar"
        Layout.preferredWidth: ModernStyle.avatarSize
        Layout.preferredHeight: ModernStyle.avatarSize

        readonly property string displayName: root.user ? root.user.name : root.controller.appName

        Accessible.role: Accessible.Graphic
        Accessible.name: displayName

        Rectangle {
            anchors.fill: parent
            radius: width / 2
            color: ModernStyle.accentSoft

            ModernLabel {
                anchors.centerIn: parent
                text: root.initials(avatar.displayName)
                color: ModernStyle.accentText
                font.pixelSize: ModernStyle.titleSize
                font.weight: Font.DemiBold
                visible: avatarImage.status !== Image.Ready
            }

            Image {
                id: avatarImage
                anchors.fill: parent
                source: root.user ? root.user.avatar : ""
                sourceSize.width: ModernStyle.avatarSize
                sourceSize.height: ModernStyle.avatarSize
                fillMode: Image.PreserveAspectCrop
                visible: status === Image.Ready
            }
        }

        StatusDot {
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.rightMargin: -2
            anchors.bottomMargin: -2
            state: root.controller.syncState
            visible: root.user !== null
        }

        HoverHandler {
            id: avatarHover
        }

        ToolTip.visible: avatarHover.hovered
        ToolTip.text: displayName
        ToolTip.delay: Qt.styleHints.mousePressAndHoldInterval
    }

    ColumnLayout {
        Layout.fillWidth: true
        spacing: ModernStyle.space1

        ServerLogo {
            objectName: "modernPopupServerLogo"
            Layout.maximumWidth: parent.width
            source: root.controller.serverLogo
            brandColor: root.controller.brandColor
            drawnOnBrandColor: root.controller.hasServerLogo
            fallbackText: root.user ? root.user.name : root.controller.appName
        }

        ModernLabel {
            objectName: "modernPopupServerAddress"
            Layout.fillWidth: true
            text: root.user ? root.user.server : qsTr("No account configured")
            color: ModernStyle.textSecondary
            font.pixelSize: ModernStyle.smallSize
            elide: Text.ElideRight
        }
    }

    RowLayout {
        spacing: ModernStyle.space1

        PopupIconButton {
            objectName: "modernPopupOpenFolderButton"
            iconName: "folder-open"
            toolTipText: qsTr("Open local folder")
            visible: root.user !== null && (root.user.hasLocalFolder || root.user.hasFileProvider)
            onClicked: root.controller.openLocalFolder()
        }

        PopupIconButton {
            objectName: "modernPopupOpenWebButton"
            iconName: "open-web"
            toolTipText: qsTr("Open in browser")
            visible: root.user !== null
            onClicked: root.controller.openInBrowser()
        }

        PopupIconButton {
            id: settingsButton
            objectName: "modernPopupSettingsButton"
            iconName: "settings"
            toolTipText: qsTr("Settings and more")
            onClicked: settingsMenu.open()

            PopupMenu {
                id: settingsMenu
                objectName: "modernPopupSettingsMenu"
                x: settingsButton.width - width
                y: settingsButton.height + ModernStyle.space1

                PopupMenuItem {
                    text: qsTr("Settings")
                    iconName: "settings"
                    onTriggered: root.controller.openSettings()
                }
                PopupMenuItem {
                    text: qsTr("View all activity")
                    iconName: "history"
                    enabled: root.user !== null
                    onTriggered: root.controller.openActivities()
                }
                PopupMenuItem {
                    text: qsTr("Open log folder")
                    iconName: "log"
                    onTriggered: root.controller.openLogFolder()
                }
                PopupMenuItem {
                    text: qsTr("Help")
                    iconName: "help"
                    onTriggered: root.controller.openHelp()
                }
                MenuSeparator {
                    contentItem: Rectangle {
                        implicitHeight: 1
                        color: ModernStyle.divider
                    }
                }
                PopupMenuItem {
                    //: %1 is the application name, for example "Nextcloud"
                    text: qsTr("Quit %1").arg(root.controller.appName)
                    iconName: "quit"
                    onTriggered: root.controller.quit()
                }
            }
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
