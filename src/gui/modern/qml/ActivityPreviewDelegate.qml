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

    implicitHeight: Math.max(ModernStyle.listRowMinimumHeight, contentRow.implicitHeight + 2 * ModernStyle.spacing)
    horizontalPadding: ModernStyle.padding
    verticalPadding: ModernStyle.spacing
    hoverEnabled: true

    Accessible.name: title === "" ? subtitle : subtitle === "" ? title : title + ", " + subtitle

    background: Rectangle {
        color: root.hovered || root.visualFocus ? Style.listItemHoverBackground : "transparent"
    }

    contentItem: RowLayout {
        id: contentRow
        spacing: ModernStyle.spacing

        Image {
            Layout.alignment: Qt.AlignTop
            Layout.preferredWidth: ModernStyle.listIconSize
            Layout.preferredHeight: ModernStyle.listIconSize
            sourceSize.width: ModernStyle.listIconSize
            sourceSize.height: ModernStyle.listIconSize
            source: root.modelData.icon ?? ""
            fillMode: Image.PreserveAspectFit
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: ModernStyle.smallSpacing

            RowLayout {
                Layout.fillWidth: true
                spacing: ModernStyle.spacing

                EnforcedPlainTextLabel {
                    Layout.fillWidth: true
                    text: root.title !== "" ? root.title : root.subtitle
                    color: Style.wizardPrimaryText
                    font.pixelSize: ModernStyle.bodyPixelSize
                    font.bold: root.title !== "" && root.subtitle !== ""
                    elide: Text.ElideRight
                }

                EnforcedPlainTextLabel {
                    text: root.modelData.dateTime ?? ""
                    color: Style.wizardSecondaryText
                    font.pixelSize: ModernStyle.captionPixelSize
                    visible: text !== ""
                }
            }

            EnforcedPlainTextLabel {
                Layout.fillWidth: true
                text: root.subtitle
                color: Style.wizardSecondaryText
                font.pixelSize: ModernStyle.captionPixelSize
                wrapMode: Text.Wrap
                maximumLineCount: 2
                elide: Text.ElideRight
                visible: root.title !== "" && root.subtitle !== ""
            }

            Flow {
                Layout.fillWidth: true
                spacing: ModernStyle.spacing
                visible: actionRepeater.count > 0

                Repeater {
                    id: actionRepeater
                    objectName: "modernPreviewActionRepeater"
                    model: root.actions.filter(action => (action.label ?? "") !== "" && action.actionType !== "dismiss")

                    delegate: Button {
                        id: actionButton

                        required property var modelData

                        text: modelData.label
                        font.pixelSize: ModernStyle.captionPixelSize
                        horizontalPadding: ModernStyle.padding
                        verticalPadding: ModernStyle.smallSpacing
                        hoverEnabled: true

                        background: Rectangle {
                            radius: ModernStyle.alertRadius
                            color: actionButton.down ? Style.wizardSecondaryButtonPressed : Style.wizardSecondaryButtonBackground
                            border.color: Style.wizardSecondaryButtonBorder
                            border.width: ModernStyle.popupBorderWidth
                        }

                        contentItem: EnforcedPlainTextLabel {
                            text: actionButton.text
                            font: actionButton.font
                            color: Style.wizardPrimaryText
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
            iconName: "close.svg"
            toolTipText: qsTr("Dismiss")
            visible: root.canDismiss
            onClicked: root.dismissRequested(root.modelData.activityIndex)
        }
    }
}
