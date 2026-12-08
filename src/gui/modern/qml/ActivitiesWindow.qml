/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QtQuick.Window

import "."

// Window with all activity of one account: file changes, notifications and sync problems, with filters.
// Created by Systray::showActivitiesWindow() with the same initial properties as the upstream window.
ApplicationWindow {
    id: root
    objectName: "modernActivitiesWindow"

    // Map with avatar, name, server and accentColor of the account.
    property var account: null
    property var activityUser: null
    property var activityModel: null
    property var syncStatusModel: null
    // TrayPopupController, for branding, sync control and the file manager.
    property var controller: null

    readonly property bool isCurrentUser: controller !== null && activityUser !== null && controller.currentUser === activityUser
    readonly property string syncState: controller && syncStatusModel ? controller.syncStateOf(syncStatusModel.syncIcon, syncStatusModel.syncing) : "ok"
    property string filter: "all"

    title: qsTr("Activity")
    width: ModernStyle.windowWidth
    height: ModernStyle.windowHeight
    minimumWidth: ModernStyle.windowMinimumWidth
    minimumHeight: ModernStyle.windowMinimumHeight
    color: ModernStyle.windowBackground

    Shortcut {
        sequences: [StandardKey.Close, StandardKey.Cancel]
        onActivated: root.close()
    }

    onVisibleChanged: if (visible) activityList.positionViewAtBeginning()

    // Whether a row with these ActivityListModel roles passes the current filter.
    function passesFilter(type, objectType, icon) {
        switch (filter) {
        case "files":
            return type === "File" || (type === "Activity" && objectType === "files")
        case "notifications":
            return type === "Notification"
        case "problems":
            return ModernStyle.activitySystemIconName(type, objectType, icon) === "exclamationmark.triangle"
        default:
            return true
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: ModernStyle.space5
        spacing: ModernStyle.space4

        RowLayout {
            Layout.fillWidth: true
            spacing: ModernStyle.space3

            AccountIdentity {
                Layout.fillWidth: true
                displayName: root.account ? root.account.name ?? "" : ""
                avatarSource: root.account ? root.account.avatar ?? "" : ""
                server: root.account ? root.account.server ?? "" : ""
                logo: root.controller && root.isCurrentUser ? root.controller.serverLogo : "qrc:/client/theme/colored/wizard_logo.svg"
                hasServerLogo: root.controller !== null && root.isCurrentUser && root.controller.hasServerLogo
                brandColor: root.controller ? root.controller.brandColor : ModernStyle.accent
                syncState: root.syncState
            }

            PopupIconButton {
                iconName: "open-web"
                toolTipText: qsTr("Open in browser")
                visible: root.isCurrentUser
                onClicked: root.controller.openInBrowser()
            }
        }

        ModernLabel {
            text: qsTr("Activity")
            font.family: ModernStyle.displayFontFamily
            font.pixelSize: ModernStyle.heroSize
            font.weight: Font.DemiBold
        }

        SyncStatusBar {
            Layout.fillWidth: true
            syncStatus: root.syncStatusModel
            user: root.activityUser
            syncState: root.syncState
            canPauseSync: root.controller ? root.controller.canPauseSync : false
            canResumeSync: root.controller ? root.controller.canResumeSync : false
            visible: root.syncStatusModel !== null
            onReconnectRequested: root.controller.reconnect()
            onPauseRequested: root.controller.setSyncPaused(true)
            onResumeRequested: root.controller.setSyncPaused(false)
        }

        RowLayout {
            objectName: "modernActivityFilters"
            spacing: ModernStyle.space2

            Repeater {
                model: [
                    { key: "all", label: qsTr("All") },
                    { key: "files", label: qsTr("Files") },
                    { key: "notifications", label: qsTr("Notifications") },
                    { key: "problems", label: qsTr("Problems") }
                ]

                delegate: FilterChip {
                    required property var modelData

                    text: modelData.label
                    checked: root.filter === modelData.key
                    onClicked: root.filter = modelData.key
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            radius: ModernStyle.radiusLarge
            color: ModernStyle.dark ? ModernStyle.surface : ModernStyle.windowBackground
            border.color: ModernStyle.border
            border.width: 1
            clip: true

            ListView {
                id: activityList
                objectName: "modernActivityList"
                anchors.fill: parent
                anchors.margins: ModernStyle.space1
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                model: root.activityModel
                ScrollBar.vertical: ScrollBar {
                    contentItem: Rectangle {
                        implicitWidth: ModernStyle.space1
                        radius: width / 2
                        color: ModernStyle.textTertiary
                        opacity: parent.active ? 0.8 : 0.35
                    }
                }

                delegate: ActivityRow {
                    id: row
                    width: ListView.view.width
                    visible: root.passesFilter(type, objectType, model.icon)
                    height: visible ? implicitHeight : 0
                    onClicked: root.activityModel.slotTriggerDefaultAction(index)
                    onActionTriggered: (activityIndex, actionIndex) => root.activityModel.slotTriggerAction(activityIndex, actionIndex)
                    onDismissRequested: activityIndex => root.activityModel.slotTriggerDismiss(activityIndex)
                    onContextMenuRequested: (activityIndex, position) => {
                        const targets = {}
                        if (row.openablePath !== "") {
                            targets.localPath = row.openablePath
                        }
                        if (row.link.startsWith("http")) {
                            targets.webUrl = row.link
                        }
                        contextMenu.activityIndex = activityIndex
                        contextMenu.targets = targets
                        contextMenu.canDismiss = row.isDismissable
                        contextMenu.localPath = row.openablePath
                        contextMenu.webUrl = row.link
                        if (contextMenu.hasEntries) {
                            contextMenu.popup(row, position)
                        }
                    }
                }

                ColumnLayout {
                    anchors.centerIn: parent
                    width: parent.width - 2 * ModernStyle.space6
                    spacing: ModernStyle.space3
                    visible: activityList.count === 0 || activityList.contentHeight < 1

                    ModernIcon {
                        Layout.alignment: Qt.AlignHCenter
                        name: "history"
                        size: ModernStyle.iconSize + ModernStyle.space2
                        color: ModernStyle.textTertiary
                    }

                    ModernLabel {
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignHCenter
                        text: root.filter === "all" ? qsTr("No activity yet") : qsTr("Nothing here")
                        color: ModernStyle.textSecondary
                        wrapMode: Text.Wrap
                    }
                }
            }
        }
    }

    ItemContextMenu {
        id: contextMenu

        property string localPath: ""
        property string webUrl: ""

        onOpenLocallyRequested: Qt.openUrlExternally("file:///" + localPath.replace(/^\/+/, ""))
        onShowInFolderRequested: root.controller.revealInFileManager(localPath)
        onOpenInBrowserRequested: Qt.openUrlExternally(webUrl)
        onDismissRequested: activityIndex => root.activityModel.slotTriggerDismiss(activityIndex)
    }
}
