/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

import Style
import "../../tray"
import "."

// Account row at the top of the popup: avatar, name and server, quick actions and the cog menu.
RowLayout {
    id: root

    required property var controller

    readonly property var user: controller.currentUser

    spacing: ModernStyle.spacing

    Rectangle {
        Layout.preferredWidth: ModernStyle.avatarSize
        Layout.preferredHeight: ModernStyle.avatarSize
        radius: width / 2
        color: Style.wizardAvatarPlaceholder
        clip: true

        Image {
            anchors.fill: parent
            source: root.user ? root.user.avatar : ""
            sourceSize.width: ModernStyle.avatarSize
            sourceSize.height: ModernStyle.avatarSize
            fillMode: Image.PreserveAspectCrop
            visible: status === Image.Ready
        }
    }

    ColumnLayout {
        Layout.fillWidth: true
        spacing: 0

        EnforcedPlainTextLabel {
            objectName: "modernPopupAccountName"
            Layout.fillWidth: true
            text: root.user ? root.user.name : root.controller.appName
            color: Style.wizardPrimaryText
            font.pixelSize: ModernStyle.titlePixelSize
            font.bold: true
            elide: Text.ElideRight
        }

        EnforcedPlainTextLabel {
            Layout.fillWidth: true
            text: root.user ? root.user.server : qsTr("No account configured")
            color: Style.wizardSecondaryText
            font.pixelSize: ModernStyle.captionPixelSize
            elide: Text.ElideRight
        }
    }

    PopupIconButton {
        objectName: "modernPopupOpenFolderButton"
        iconName: "folder.svg"
        toolTipText: qsTr("Open local folder")
        visible: root.user !== null && (root.user.hasLocalFolder || root.user.hasFileProvider)
        onClicked: root.controller.openLocalFolder()
    }

    PopupIconButton {
        objectName: "modernPopupOpenWebButton"
        iconName: "external.svg"
        toolTipText: qsTr("Open in browser")
        visible: root.user !== null
        onClicked: root.controller.openInBrowser()
    }

    PopupIconButton {
        id: settingsButton
        objectName: "modernPopupSettingsButton"
        iconName: "settings.svg"
        toolTipText: qsTr("Settings and more")
        onClicked: settingsMenu.open()

        Menu {
            id: settingsMenu
            objectName: "modernPopupSettingsMenu"
            y: settingsButton.height

            MenuItem {
                text: qsTr("Settings")
                onTriggered: root.controller.openSettings()
            }
            MenuItem {
                text: qsTr("View all activity")
                enabled: root.user !== null
                onTriggered: root.controller.openActivities()
            }
            MenuItem {
                text: qsTr("Open log folder")
                onTriggered: root.controller.openLogFolder()
            }
            MenuItem {
                text: qsTr("Help")
                onTriggered: root.controller.openHelp()
            }
            MenuSeparator {}
            MenuItem {
                //: %1 is the application name, for example "Nextcloud"
                text: qsTr("Quit %1").arg(root.controller.appName)
                onTriggered: root.controller.quit()
            }
        }
    }
}
