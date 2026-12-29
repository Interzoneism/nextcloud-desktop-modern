/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QtQuick.Window

import "."

// Popup shown when the tray icon is clicked: account, sync state, recent changes and notifications.
Window {
    id: root
    objectName: "modernTrayPopup"

    required property var controller

    readonly property var user: controller.currentUser
    readonly property var recentActivities: user ? user.recentActivities : []
    readonly property var notifications: user ? user.trayNotifications : []

    width: ModernStyle.popupWidth
    height: ModernStyle.popupHeight
    flags: Qt.Tool | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint | Qt.NoDropShadowWindowHint
    color: "transparent"
    title: controller.appName

    Shortcut {
        sequences: [StandardKey.Close, StandardKey.Cancel]
        onActivated: root.controller.hide()
    }

    Connections {
        target: root.controller

        function onAboutToShow() {
            tabBar.currentIndex = 0
            recentList.positionViewAtBeginning()
            notificationList.positionViewAtBeginning()
        }
    }

    Rectangle {
        anchors.fill: parent
        radius: ModernStyle.popupRadius
        color: ModernStyle.windowBackground
        border.color: ModernStyle.border
        border.width: ModernStyle.popupBorderWidth
        clip: true

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: ModernStyle.popupBorderWidth
            spacing: 0

            PopupHeader {
                Layout.fillWidth: true
                Layout.leftMargin: ModernStyle.space4
                Layout.rightMargin: ModernStyle.space3
                Layout.topMargin: ModernStyle.space4
                Layout.bottomMargin: ModernStyle.space3
                controller: root.controller
            }

            SyncStatusBar {
                Layout.fillWidth: true
                Layout.leftMargin: ModernStyle.space3
                Layout.rightMargin: ModernStyle.space3
                Layout.bottomMargin: ModernStyle.space2
                syncStatus: root.controller.syncStatus
                user: root.user
                syncState: root.controller.syncState
                waitingForServer: root.controller.transfers.waitingForServer
                canPauseSync: root.controller.canPauseSync
                canResumeSync: root.controller.canResumeSync
                visible: root.user !== null
                onReconnectRequested: root.controller.reconnect()
                onPauseRequested: root.controller.setSyncPaused(true)
                onResumeRequested: root.controller.setSyncPaused(false)
            }

            TransferList {
                objectName: "modernPopupTransferList"
                Layout.fillWidth: true
                Layout.leftMargin: ModernStyle.space3
                Layout.rightMargin: ModernStyle.space3
                Layout.bottomMargin: ModernStyle.space2
                transfers: root.controller.transfers
                visible: root.controller.transfers.count > 0
            }

            AccountAlertBanner {
                objectName: "modernPopupAccountAlert"
                Layout.fillWidth: true
                Layout.leftMargin: ModernStyle.space3
                Layout.rightMargin: ModernStyle.space3
                Layout.bottomMargin: ModernStyle.space2
                alert: root.user ? root.user.accountAlert : null
                onClicked: root.controller.openActivities()
            }

            TabBar {
                id: tabBar
                objectName: "modernPopupTabBar"
                Layout.fillWidth: true
                Layout.leftMargin: ModernStyle.space3
                Layout.rightMargin: ModernStyle.space3
                Layout.topMargin: ModernStyle.space1
                Layout.bottomMargin: ModernStyle.space1
                padding: ModernStyle.space1
                spacing: ModernStyle.space1
                background: Rectangle {
                    implicitHeight: ModernStyle.segmentedHeight
                    radius: ModernStyle.radius
                    color: ModernStyle.surface
                }

                PopupTabButton {
                    text: qsTr("Recent")
                }
                PopupTabButton {
                    text: qsTr("Notifications")
                    counter: root.notifications.length
                }
            }

            StackLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                currentIndex: tabBar.currentIndex

                ActivityPreviewList {
                    id: recentList
                    controller: root.controller
                    objectName: "modernPopupRecentList"
                    model: root.recentActivities
                    emptyIconName: "history"
                    emptyText: root.user ? qsTr("No recent file changes") : qsTr("Add an account to see your recent file changes")
                    onItemClicked: root.controller.openActivities()
                }

                ActivityPreviewList {
                    id: notificationList
                    controller: root.controller
                    objectName: "modernPopupNotificationList"
                    model: root.notifications
                    emptyIconName: "alert"
                    emptyText: qsTr("You're all caught up")
                    onItemClicked: item => root.controller.openNotification(item.opensSettings ?? false)
                    onActionTriggered: (activityIndex, actionIndex, actionType) => root.controller.triggerNotificationAction(activityIndex, actionIndex, actionType)
                    onDismissRequested: activityIndex => root.controller.dismissNotification(activityIndex)
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: ModernStyle.popupBorderWidth
                color: ModernStyle.divider
            }

            ItemDelegate {
                id: viewAllButton
                objectName: "modernPopupViewAllButton"
                Layout.fillWidth: true
                Layout.margins: ModernStyle.space1
                horizontalPadding: ModernStyle.space3
                verticalPadding: ModernStyle.space2 + 2
                enabled: root.user !== null
                hoverEnabled: true
                background: Rectangle {
                    radius: ModernStyle.radius
                    color: viewAllButton.down ? ModernStyle.pressed : viewAllButton.hovered ? ModernStyle.hover : "transparent"
                }
                contentItem: RowLayout {
                    spacing: ModernStyle.space2

                    ModernIcon {
                        name: "history"
                        size: ModernStyle.smallIconSize
                        color: viewAllButton.enabled ? ModernStyle.accentText : ModernStyle.textDisabled
                    }

                    ModernLabel {
                        Layout.fillWidth: true
                        text: qsTr("View all activity")
                        color: viewAllButton.enabled ? ModernStyle.accentText : ModernStyle.textDisabled
                        font.weight: Font.DemiBold
                    }

                    ModernIcon {
                        name: "chevron-right"
                        size: ModernStyle.smallIconSize
                        color: viewAllButton.enabled ? ModernStyle.accentText : ModernStyle.textDisabled
                    }
                }
                onClicked: root.controller.openActivities()
            }
        }
    }
}
