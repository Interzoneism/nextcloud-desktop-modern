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

// Highlighted row for an account problem that needs attention, such as sync errors or conflicts.
ItemDelegate {
    id: root

    required property var alert

    readonly property string title: alert ? alert.title ?? "" : ""

    visible: title !== ""
    horizontalPadding: ModernStyle.padding
    verticalPadding: ModernStyle.spacing
    hoverEnabled: true
    Accessible.name: title

    background: Rectangle {
        radius: ModernStyle.alertRadius
        color: root.hovered ? Style.listItemHoverBackground : Style.wizardRowBackground
        border.color: Style.wizardWarningBorder
        border.width: ModernStyle.popupBorderWidth
    }

    contentItem: RowLayout {
        spacing: ModernStyle.spacing

        Image {
            Layout.preferredWidth: ModernStyle.iconSize
            Layout.preferredHeight: ModernStyle.iconSize
            sourceSize.width: ModernStyle.iconSize
            sourceSize.height: ModernStyle.iconSize
            source: root.alert ? root.alert.icon ?? "" : ""
        }

        EnforcedPlainTextLabel {
            Layout.fillWidth: true
            text: root.title
            color: Style.wizardWarningText
            font.pixelSize: ModernStyle.bodyPixelSize
            elide: Text.ElideRight
        }

        EnforcedPlainTextLabel {
            text: qsTr("Details")
            color: Style.wizardWarningText
            font.pixelSize: ModernStyle.captionPixelSize
        }
    }
}
