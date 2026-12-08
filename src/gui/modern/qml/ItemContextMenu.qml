/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

import QtQuick
import QtQuick.Controls.Basic

import "."

// Right-click menu of a Recent or Notifications row. Entries appear only when the row has a matching target.
PopupMenu {
    id: root

    property int activityIndex: -1
    // Map from TrayPopupController.itemTargets(): "localPath" and "webUrl".
    property var targets: ({})
    property bool canDismiss: false

    readonly property bool hasLocalFile: (targets.localPath ?? "") !== ""
    readonly property bool hasWebUrl: (targets.webUrl ?? "") !== ""
    readonly property bool hasEntries: hasLocalFile || hasWebUrl || canDismiss

    signal openLocallyRequested(int activityIndex)
    signal showInFolderRequested(int activityIndex)
    signal openInBrowserRequested(int activityIndex)
    signal dismissRequested(int activityIndex)

    PopupMenuItem {
        objectName: "modernContextMenuOpen"
        text: qsTr("Open")
        iconName: "open-file"
        visible: root.hasLocalFile
        height: visible ? implicitHeight : 0
        onTriggered: root.openLocallyRequested(root.activityIndex)
    }
    PopupMenuItem {
        objectName: "modernContextMenuShowInFolder"
        text: Qt.platform.os === "windows" ? qsTr("Show in File Explorer") : qsTr("Show in folder")
        iconName: "folder-open"
        visible: root.hasLocalFile
        height: visible ? implicitHeight : 0
        onTriggered: root.showInFolderRequested(root.activityIndex)
    }
    PopupMenuItem {
        objectName: "modernContextMenuOpenInBrowser"
        text: qsTr("Open in browser")
        iconName: "globe"
        visible: root.hasWebUrl
        height: visible ? implicitHeight : 0
        onTriggered: root.openInBrowserRequested(root.activityIndex)
    }
    PopupMenuItem {
        objectName: "modernContextMenuDismiss"
        text: qsTr("Dismiss")
        iconName: "dismiss"
        visible: root.canDismiss
        height: visible ? implicitHeight : 0
        onTriggered: root.dismissRequested(root.activityIndex)
    }
}
