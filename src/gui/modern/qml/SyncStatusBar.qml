/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

import "."

// Card with the overall sync state of the current account, its progress and pause or resume.
Rectangle {
    id: root

    required property var controller

    readonly property var syncStatus: controller.syncStatus
    readonly property var user: controller.currentUser
    readonly property string syncState: controller.syncState
    readonly property color stateColor: ModernStyle.syncStateColor(syncState)

    implicitHeight: content.implicitHeight + 2 * ModernStyle.space3
    radius: ModernStyle.radius
    color: ModernStyle.surface

    ColumnLayout {
        id: content
        anchors.fill: parent
        anchors.margins: ModernStyle.space3
        spacing: ModernStyle.space2

        RowLayout {
            Layout.fillWidth: true
            spacing: ModernStyle.space3

            ModernIcon {
                Layout.alignment: Qt.AlignVCenter
                name: ModernStyle.syncStateIcon(root.syncState)
                color: root.stateColor

                RotationAnimator on rotation {
                    from: 0
                    to: 360
                    duration: 1200
                    loops: Animation.Infinite
                    running: root.syncState === "syncing" && root.visible
                    onRunningChanged: if (!running) parent.rotation = 0
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 1

                ModernLabel {
                    objectName: "modernPopupSyncStatus"
                    Layout.fillWidth: true
                    text: root.syncStatus.syncStatusString
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight
                }

                ModernLabel {
                    Layout.fillWidth: true
                    text: root.syncStatus.syncStatusDetailString
                    color: ModernStyle.textSecondary
                    font.pixelSize: ModernStyle.captionSize
                    elide: Text.ElideRight
                    visible: text !== ""
                }
            }

            PopupIconButton {
                objectName: "modernPopupReconnectButton"
                iconName: "plug-disconnected"
                toolTipText: qsTr("Log in")
                visible: root.user !== null && !root.user.isConnected
                onClicked: root.controller.reconnect()
            }

            PopupIconButton {
                objectName: "modernPopupPauseButton"
                iconName: "pause"
                toolTipText: qsTr("Pause sync")
                visible: root.controller.canPauseSync
                onClicked: root.controller.setSyncPaused(true)
            }

            PopupIconButton {
                objectName: "modernPopupResumeButton"
                iconName: "play"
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
                color: ModernStyle.border
            }

            contentItem: Item {
                Rectangle {
                    width: parent.width * root.syncStatus.syncProgress
                    height: parent.height
                    radius: height / 2
                    color: ModernStyle.accent

                    Behavior on width {
                        NumberAnimation {
                            duration: 200
                            easing.type: Easing.OutCubic
                        }
                    }
                }
            }
        }
    }
}
