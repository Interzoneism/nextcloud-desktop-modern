/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QtQuick.Window

import Style
import "../../tray"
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
        color: Style.wizardWindowBackground
        border.color: Style.wizardRowBorder
        border.width: ModernStyle.popupBorderWidth
        clip: true

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: ModernStyle.popupBorderWidth
            spacing: 0

            PopupHeader {
                Layout.fillWidth: true
                Layout.margins: ModernStyle.padding
                controller: root.controller
            }

            SyncStatusBar {
                Layout.fillWidth: true
                Layout.leftMargin: ModernStyle.padding
                Layout.rightMargin: ModernStyle.padding
                Layout.bottomMargin: ModernStyle.spacing
                controller: root.controller
                visible: root.user !== null
            }

            AccountAlertBanner {
                objectName: "modernPopupAccountAlert"
                Layout.fillWidth: true
                Layout.leftMargin: ModernStyle.padding
                Layout.rightMargin: ModernStyle.padding
                Layout.bottomMargin: ModernStyle.spacing
                alert: root.user ? root.user.accountAlert : null
                onClicked: root.controller.openActivities()
            }

            TabBar {
                id: tabBar
                objectName: "modernPopupTabBar"
                Layout.fillWidth: true
                background: Rectangle {
                    color: "transparent"
                    Rectangle {
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.bottom: parent.bottom
                        height: ModernStyle.popupBorderWidth
                        color: Style.wizardRowBorder
                    }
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
                    objectName: "modernPopupRecentList"
                    model: root.recentActivities
                    emptyIconName: "activity.svg"
                    emptyText: root.user ? qsTr("No recent file changes") : qsTr("Add an account to see your recent file changes")
                    onItemClicked: root.controller.openActivities()
                }

                ActivityPreviewList {
                    id: notificationList
                    objectName: "modernPopupNotificationList"
                    model: root.notifications
                    emptyIconName: "bell.svg"
                    emptyText: qsTr("No notifications")
                    onItemClicked: item => root.controller.openNotification(item.opensSettings ?? false)
                    onActionTriggered: (activityIndex, actionIndex, actionType) => root.controller.triggerNotificationAction(activityIndex, actionIndex, actionType)
                    onDismissRequested: activityIndex => root.controller.dismissNotification(activityIndex)
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: ModernStyle.popupBorderWidth
                color: Style.wizardRowBorder
            }

            ItemDelegate {
                objectName: "modernPopupViewAllButton"
                Layout.fillWidth: true
                horizontalPadding: ModernStyle.padding
                enabled: root.user !== null
                hoverEnabled: true
                background: Rectangle {
                    color: parent.hovered ? Style.listItemHoverBackground : "transparent"
                }
                contentItem: EnforcedPlainTextLabel {
                    text: qsTr("View all activity")
                    color: parent.enabled ? Style.accentColor : Style.wizardDisabledText
                    font.pixelSize: ModernStyle.bodyPixelSize
                    horizontalAlignment: Text.AlignHCenter
                }
                onClicked: root.controller.openActivities()
            }
        }
    }
}
