/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

import "."

// One row of the Activity window, built from the roles of ActivityListModel.
ItemDelegate {
    id: root

    required property int index
    required property string subject
    required property string message
    required property string displayPath
    // The objectName and icon roles would shadow properties of the button, so they are read through the model.
    required property var model
    required property string objectType
    required property string type
    required property string dateTime
    required property var linksForActionButtons
    required property bool isDismissable
    required property string openablePath
    required property string link

    readonly property string systemIconName: ModernStyle.activitySystemIconName(type, objectType, model.icon)
    readonly property string fileName: {
        const path = displayPath !== "" ? displayPath : objectType === "files" ? (model.objectName ?? "") : ""
        const parts = path.split("/").filter(part => part !== "")
        return parts.length > 0 ? parts[parts.length - 1] : ""
    }
    readonly property string title: fileName !== "" ? fileName : subject
    readonly property string subtitle: fileName !== "" ? subject : message
    readonly property var actionButtons: (linksForActionButtons ?? []).filter(link => (link.label ?? "") !== "" && link.verb !== "REPLY")

    signal actionTriggered(int activityIndex, int actionIndex)
    signal dismissRequested(int activityIndex)
    signal contextMenuRequested(int activityIndex, point position)

    implicitHeight: Math.max(ModernStyle.listRowMinimumHeight, contentRow.implicitHeight + 2 * ModernStyle.space3)
    horizontalPadding: ModernStyle.space4
    verticalPadding: ModernStyle.space3
    hoverEnabled: true

    Accessible.name: subtitle === "" ? title : title + ", " + subtitle

    TapHandler {
        acceptedButtons: Qt.RightButton
        onTapped: eventPoint => root.contextMenuRequested(root.index, eventPoint.position)
    }

    Keys.onMenuPressed: root.contextMenuRequested(root.index, Qt.point(root.width / 2, root.height / 2))

    background: Rectangle {
        radius: ModernStyle.radius
        color: root.down ? ModernStyle.pressed : root.hovered || root.visualFocus ? ModernStyle.hover : "transparent"
    }

    contentItem: RowLayout {
        id: contentRow
        spacing: ModernStyle.space3

        FileTile {
            Layout.alignment: Qt.AlignTop
            fileName: root.fileName
            systemIconName: root.systemIconName
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 2

            RowLayout {
                Layout.fillWidth: true
                spacing: ModernStyle.space2

                ModernLabel {
                    Layout.fillWidth: true
                    text: root.title
                    font.weight: Font.Medium
                    elide: Text.ElideMiddle
                }

                ModernLabel {
                    text: root.dateTime
                    color: ModernStyle.textTertiary
                    font.pixelSize: ModernStyle.smallSize
                    visible: text !== ""
                }
            }

            ModernLabel {
                Layout.fillWidth: true
                text: root.subtitle
                color: ModernStyle.textSecondary
                font.pixelSize: ModernStyle.captionSize
                wrapMode: Text.Wrap
                maximumLineCount: 3
                elide: Text.ElideRight
                visible: text !== ""
            }

            ModernLabel {
                objectName: "modernActivityRowDetails"
                Layout.fillWidth: true
                text: root.fileName !== "" ? root.message : ""
                color: root.systemIconName === "exclamationmark.triangle" ? ModernStyle.warning : ModernStyle.textSecondary
                font.pixelSize: ModernStyle.captionSize
                wrapMode: Text.Wrap
                maximumLineCount: 3
                elide: Text.ElideRight
                visible: text !== ""
            }

            Flow {
                Layout.fillWidth: true
                Layout.topMargin: ModernStyle.space1
                spacing: ModernStyle.space2
                visible: root.actionButtons.length > 0

                Repeater {
                    model: root.actionButtons

                    delegate: ModernButton {
                        required property var modelData
                        required property int index

                        text: modelData.label
                        primary: index === 0
                        onClicked: root.actionTriggered(root.index, modelData.actionIndex)
                    }
                }
            }
        }

        PopupIconButton {
            Layout.alignment: Qt.AlignTop
            Layout.preferredWidth: ModernStyle.iconButtonSize - ModernStyle.space2
            Layout.preferredHeight: ModernStyle.iconButtonSize - ModernStyle.space2
            iconName: "dismiss"
            iconColor: ModernStyle.textTertiary
            toolTipText: qsTr("Dismiss")
            visible: root.isDismissable
            onClicked: root.dismissRequested(root.index)
        }
    }
}
