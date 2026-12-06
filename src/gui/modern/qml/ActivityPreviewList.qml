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

// Scrollable list of activity preview rows with a message for the empty state.
ListView {
    id: root

    required property string emptyIconName
    required property string emptyText

    signal itemClicked(var item)
    signal actionTriggered(int activityIndex, int actionIndex, string actionType)
    signal dismissRequested(int activityIndex)

    clip: true
    boundsBehavior: Flickable.StopAtBounds
    ScrollBar.vertical: ScrollBar {}

    delegate: ActivityPreviewDelegate {
        width: ListView.view.width
        onClicked: root.itemClicked(modelData)
        onActionTriggered: (activityIndex, actionIndex, actionType) => root.actionTriggered(activityIndex, actionIndex, actionType)
        onDismissRequested: activityIndex => root.dismissRequested(activityIndex)
    }

    ColumnLayout {
        anchors.centerIn: parent
        width: parent.width - 2 * ModernStyle.padding
        spacing: ModernStyle.spacing
        visible: root.count === 0

        Image {
            Layout.alignment: Qt.AlignHCenter
            Layout.preferredWidth: ModernStyle.avatarSize
            Layout.preferredHeight: ModernStyle.avatarSize
            sourceSize.width: ModernStyle.avatarSize
            sourceSize.height: ModernStyle.avatarSize
            source: ModernStyle.iconSource(root.emptyIconName, Style.wizardSecondaryText)
        }

        EnforcedPlainTextLabel {
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignHCenter
            text: root.emptyText
            color: Style.wizardSecondaryText
            font.pixelSize: ModernStyle.bodyPixelSize
            wrapMode: Text.Wrap
        }
    }
}
