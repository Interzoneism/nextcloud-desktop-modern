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

// Overall sync state of the current account with progress and pause or resume.
ColumnLayout {
    id: root

    required property var controller

    readonly property var syncStatus: controller.syncStatus
    readonly property var user: controller.currentUser

    spacing: ModernStyle.smallSpacing

    RowLayout {
        Layout.fillWidth: true
        spacing: ModernStyle.spacing

        Image {
            Layout.preferredWidth: ModernStyle.listIconSize
            Layout.preferredHeight: ModernStyle.listIconSize
            sourceSize.width: ModernStyle.listIconSize
            sourceSize.height: ModernStyle.listIconSize
            source: root.syncStatus.syncIcon
            fillMode: Image.PreserveAspectFit
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 0

            EnforcedPlainTextLabel {
                objectName: "modernPopupSyncStatus"
                Layout.fillWidth: true
                text: root.syncStatus.syncStatusString
                color: Style.wizardPrimaryText
                font.pixelSize: ModernStyle.bodyPixelSize
                elide: Text.ElideRight
            }

            EnforcedPlainTextLabel {
                Layout.fillWidth: true
                text: root.syncStatus.syncStatusDetailString
                color: Style.wizardSecondaryText
                font.pixelSize: ModernStyle.captionPixelSize
                elide: Text.ElideRight
                visible: text !== ""
            }
        }

        PopupIconButton {
            objectName: "modernPopupReconnectButton"
            iconName: "state-offline.svg"
            toolTipText: qsTr("Log in")
            visible: root.user !== null && !root.user.isConnected
            onClicked: root.controller.reconnect()
        }

        PopupIconButton {
            objectName: "modernPopupPauseButton"
            iconName: "state-pause.svg"
            toolTipText: qsTr("Pause sync")
            visible: root.controller.canPauseSync
            onClicked: root.controller.setSyncPaused(true)
        }

        PopupIconButton {
            objectName: "modernPopupResumeButton"
            iconName: "state-sync.svg"
            toolTipText: qsTr("Resume sync")
            visible: root.controller.canResumeSync
            onClicked: root.controller.setSyncPaused(false)
        }
    }

    ProgressBar {
        Layout.fillWidth: true
        Layout.preferredHeight: ModernStyle.progressBarHeight
        visible: root.syncStatus.syncing
        from: 0
        to: 1
        value: root.syncStatus.syncProgress

        background: Rectangle {
            radius: height / 2
            color: Style.wizardRowBorder
        }

        contentItem: Item {
            Rectangle {
                width: parent.width * root.syncStatus.syncProgress
                height: parent.height
                radius: height / 2
                color: Style.accentColor
            }
        }
    }
}
