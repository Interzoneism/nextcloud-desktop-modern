/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

import QtQuick
import QtQuick.Layouts

import "."

// Card with the files being uploaded or downloaded right now.
Rectangle {
    id: root

    // TransferListModel
    property var transfers: null

    implicitHeight: content.implicitHeight + 2 * ModernStyle.space3
    radius: ModernStyle.radius
    color: ModernStyle.surface

    ColumnLayout {
        id: content
        anchors.fill: parent
        anchors.margins: ModernStyle.space3
        spacing: ModernStyle.space3

        Repeater {
            objectName: "modernTransferRepeater"
            model: root.transfers

            TransferRow {
                Layout.fillWidth: true
            }
        }

        ModernLabel {
            objectName: "modernTransferHiddenCount"
            Layout.fillWidth: true
            //: %1 is the number of files being transferred that are not listed, e.g. "More files in progress: 4"
            text: qsTr("More files in progress: %1").arg(root.transfers ? root.transfers.hiddenCount : 0)
            color: ModernStyle.textSecondary
            font.pixelSize: ModernStyle.captionSize
            visible: root.transfers !== null && root.transfers.hiddenCount > 0
        }
    }
}
