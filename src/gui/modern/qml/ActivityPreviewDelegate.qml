/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

import "."

// One row of the Recent or Notifications tab, built from an activity preview map.
ItemDelegate {
    id: root

    required property var modelData
    required property int index

    readonly property string title: modelData.title ?? ""
    readonly property string subtitle: modelData.subtitle ?? ""
    readonly property var actions: modelData.actions ?? []
    readonly property bool canDismiss: modelData.canDismiss ?? false

    signal actionTriggered(int activityIndex, int actionIndex, string actionType)
    signal dismissRequested(int activityIndex)
    signal contextMenuRequested(int activityIndex, point position)

    implicitHeight: Math.max(ModernStyle.listRowMinimumHeight, contentRow.implicitHeight + 2 * ModernStyle.space2)
    leftInset: ModernStyle.space2
    rightInset: ModernStyle.space2
    horizontalPadding: ModernStyle.space4
    verticalPadding: ModernStyle.space2
    hoverEnabled: true

    Accessible.name: title === "" ? subtitle : subtitle === "" ? title : title + ", " + subtitle

    TapHandler {
        acceptedButtons: Qt.RightButton
        onTapped: eventPoint => root.contextMenuRequested(root.modelData.activityIndex, eventPoint.position)
    }

    Keys.onMenuPressed: root.contextMenuRequested(root.modelData.activityIndex, Qt.point(root.width / 2, root.height / 2))

    background: Rectangle {
        radius: ModernStyle.radius
        color: root.down ? ModernStyle.pressed : root.hovered || root.visualFocus ? ModernStyle.hover : "transparent"
    }

    contentItem: RowLayout {
        id: contentRow
        spacing: ModernStyle.space3

        FileTile {
            Layout.alignment: Qt.AlignTop
            fileName: root.title
            systemIconName: root.modelData.systemIconName ?? ""
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 2

            RowLayout {
                Layout.fillWidth: true
                spacing: ModernStyle.space2

                ModernLabel {
                    Layout.fillWidth: true
                    text: root.title !== "" ? root.title : root.subtitle
                    font.weight: Font.Medium
                    elide: Text.ElideMiddle
                }

                ModernLabel {
                    text: ModernStyle.relativeTime(root.modelData.dateTime)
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
                maximumLineCount: 2
                elide: Text.ElideRight
                visible: root.title !== "" && root.subtitle !== ""
            }

            Flow {
                Layout.fillWidth: true
                Layout.topMargin: ModernStyle.space1
                spacing: ModernStyle.space2
                visible: actionRepeater.count > 0

                Repeater {
                    id: actionRepeater
                    objectName: "modernPreviewActionRepeater"
                    model: root.actions.filter(action => (action.label ?? "") !== "" && action.actionType !== "dismiss")

                    delegate: Button {
                        id: actionButton

                        required property var modelData
                        required property int index

                        readonly property bool primary: index === 0

                        text: modelData.label
                        font.family: ModernStyle.fontFamily
                        font.pixelSize: ModernStyle.captionSize
                        font.weight: Font.DemiBold
                        horizontalPadding: ModernStyle.space3
                        verticalPadding: ModernStyle.space1 + 1
                        hoverEnabled: true

                        background: Rectangle {
                            radius: ModernStyle.radiusSmall
                            color: actionButton.primary
                                   ? (actionButton.down ? Qt.darker(ModernStyle.accent, 1.15) : actionButton.hovered ? Qt.lighter(ModernStyle.accent, 1.1) : ModernStyle.accent)
                                   : (actionButton.down ? ModernStyle.pressed : actionButton.hovered ? ModernStyle.hover : ModernStyle.surfaceRaised)
                            border.color: actionButton.primary ? "transparent" : ModernStyle.border
                            border.width: 1
                        }

                        contentItem: ModernLabel {
                            text: actionButton.text
                            font: actionButton.font
                            color: actionButton.primary ? ModernStyle.textOnAccent : ModernStyle.textPrimary
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }

                        onClicked: root.actionTriggered(root.modelData.activityIndex, modelData.actionIndex, modelData.actionType ?? "")
                    }
                }
            }
        }

        PopupIconButton {
            objectName: "modernPreviewDismissButton"
            Layout.alignment: Qt.AlignTop
            Layout.preferredWidth: ModernStyle.iconButtonSize - ModernStyle.space2
            Layout.preferredHeight: ModernStyle.iconButtonSize - ModernStyle.space2
            iconName: "dismiss"
            toolTipText: qsTr("Dismiss")
            iconColor: ModernStyle.textTertiary
            visible: root.canDismiss
            onClicked: root.dismissRequested(root.modelData.activityIndex)
        }
    }
}
