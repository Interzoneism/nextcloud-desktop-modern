/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

import QtQuick
import QtQuick.Layouts

import "."

// One file being uploaded or downloaded: the finished step, the current step, amounts and advice.
RowLayout {
    id: root

    required property int index
    required property string fileName
    required property string completedStep
    required property string status
    required property string detail
    required property string note
    required property real progress
    required property bool waiting

    spacing: ModernStyle.space3

    FileTile {
        Layout.alignment: Qt.AlignTop
        fileName: root.fileName
        systemIconName: "doc"
    }

    ColumnLayout {
        Layout.fillWidth: true
        spacing: 2

        ModernLabel {
            Layout.fillWidth: true
            text: root.fileName
            font.weight: Font.DemiBold
            elide: Text.ElideMiddle
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: ModernStyle.space1
            visible: root.completedStep !== ""

            ModernIcon {
                name: "checkmark"
                size: ModernStyle.captionSize
                color: ModernStyle.success
            }

            ModernLabel {
                objectName: "modernTransferCompletedStep"
                Layout.fillWidth: true
                text: root.completedStep
                color: ModernStyle.textSecondary
                font.pixelSize: ModernStyle.captionSize
                elide: Text.ElideRight
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: ModernStyle.space1

            ModernIcon {
                name: "sync"
                size: ModernStyle.captionSize
                color: ModernStyle.accentText
                visible: root.waiting
            }

            ModernLabel {
                objectName: "modernTransferStatus"
                Layout.fillWidth: true
                text: root.status
                font.pixelSize: ModernStyle.captionSize
                elide: Text.ElideRight
            }
        }

        ModernProgressBar {
            Layout.fillWidth: true
            Layout.topMargin: ModernStyle.space1
            Layout.bottomMargin: ModernStyle.space1
            visible: !root.waiting
            value: root.progress
        }

        ModernLabel {
            objectName: "modernTransferDetail"
            Layout.fillWidth: true
            text: root.detail
            color: ModernStyle.textSecondary
            font.pixelSize: ModernStyle.captionSize
            wrapMode: Text.WordWrap
            visible: text !== ""
        }

        // The advice is the same for every waiting file, so one copy is enough.
        ModernLabel {
            objectName: "modernTransferNote"
            Layout.fillWidth: true
            Layout.topMargin: ModernStyle.space1
            text: root.note
            color: ModernStyle.textSecondary
            font.pixelSize: ModernStyle.smallSize
            wrapMode: Text.WordWrap
            visible: text !== "" && root.index === 0
        }
    }
}
