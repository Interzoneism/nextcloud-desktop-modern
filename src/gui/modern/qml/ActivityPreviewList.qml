/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

import "."

// Scrollable list of activity preview rows with an illustrated message for the empty state.
ListView {
    id: root

    required property string emptyIconName
    required property string emptyText

    signal itemClicked(var item)
    signal actionTriggered(int activityIndex, int actionIndex, string actionType)
    signal dismissRequested(int activityIndex)

    // Supplies itemTargets(), openItemLocally(), showItemInFolder() and openItemInBrowser() for the context menu.
    property var controller: null

    clip: true
    boundsBehavior: Flickable.StopAtBounds
    topMargin: ModernStyle.space1
    bottomMargin: ModernStyle.space1
    spacing: 2
    ScrollBar.vertical: ScrollBar {
        policy: ScrollBar.AsNeeded
        contentItem: Rectangle {
            implicitWidth: ModernStyle.space1
            radius: width / 2
            color: ModernStyle.textTertiary
            opacity: parent.active ? 0.8 : 0.35
        }
    }

    delegate: ActivityPreviewDelegate {
        id: row
        width: ListView.view.width
        onClicked: root.itemClicked(modelData)
        onActionTriggered: (activityIndex, actionIndex, actionType) => root.actionTriggered(activityIndex, actionIndex, actionType)
        onDismissRequested: activityIndex => root.dismissRequested(activityIndex)
        onContextMenuRequested: (activityIndex, position) => root.openContextMenu(row, activityIndex, row.canDismiss, position)
    }

    ItemContextMenu {
        id: contextMenu
        objectName: "modernPreviewContextMenu"
        onOpenLocallyRequested: activityIndex => root.controller.openItemLocally(activityIndex)
        onShowInFolderRequested: activityIndex => root.controller.showItemInFolder(activityIndex)
        onOpenInBrowserRequested: activityIndex => root.controller.openItemInBrowser(activityIndex)
        onDismissRequested: activityIndex => root.dismissRequested(activityIndex)
    }

    function openContextMenu(row, activityIndex, canDismiss, position) {
        if (!controller) {
            return
        }
        contextMenu.activityIndex = activityIndex
        contextMenu.targets = controller.itemTargets(activityIndex)
        contextMenu.canDismiss = canDismiss
        if (!contextMenu.hasEntries) {
            return
        }
        contextMenu.popup(row, position)
    }

    ColumnLayout {
        anchors.centerIn: parent
        width: parent.width - 2 * ModernStyle.space6
        spacing: ModernStyle.space3
        visible: root.count === 0

        Rectangle {
            Layout.alignment: Qt.AlignHCenter
            Layout.preferredWidth: ModernStyle.avatarSize + ModernStyle.space4
            Layout.preferredHeight: ModernStyle.avatarSize + ModernStyle.space4
            radius: width / 2
            color: ModernStyle.surface

            ModernIcon {
                anchors.centerIn: parent
                name: root.emptyIconName
                size: ModernStyle.iconSize + ModernStyle.space1
                color: ModernStyle.textTertiary
            }
        }

        ModernLabel {
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignHCenter
            text: root.emptyText
            color: ModernStyle.textSecondary
            wrapMode: Text.Wrap
        }
    }
}
