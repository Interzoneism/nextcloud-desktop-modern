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

    AccountIdentity {
        Layout.fillWidth: true
        displayName: root.user ? root.user.name : root.controller.appName
        avatarSource: root.user ? root.user.avatar : ""
        server: root.user ? root.user.server : qsTr("No account configured")
        logo: root.controller.serverLogo
        hasServerLogo: root.controller.hasServerLogo
        brandColor: root.controller.brandColor
        syncState: root.controller.syncState
        showSyncState: root.user !== null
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
}
