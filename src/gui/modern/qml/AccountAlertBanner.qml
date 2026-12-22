/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

import "."

// Highlighted card for an account problem that needs attention, such as sync errors or conflicts.
ItemDelegate {
    id: root

    required property var alert

    readonly property string title: alert ? alert.title ?? "" : ""

    visible: title !== ""
    horizontalPadding: ModernStyle.space3
    verticalPadding: ModernStyle.space2 + 2
    hoverEnabled: true

    Accessible.name: title

    background: Rectangle {
        radius: ModernStyle.radius
        color: root.hovered ? Qt.darker(ModernStyle.warningSoft, ModernStyle.dark ? 0.9 : 1.03) : ModernStyle.warningSoft
        border.color: ModernStyle.warningBorder
        border.width: 1
    }

    contentItem: RowLayout {
        spacing: ModernStyle.space3

        ModernIcon {
            name: "status-warning"
            color: ModernStyle.warning
        }

        ModernLabel {
            Layout.fillWidth: true
            text: root.title
            font.weight: Font.Medium
            elide: Text.ElideRight
        }

        ModernLabel {
            text: qsTr("Details")
            color: ModernStyle.warning
            font.pixelSize: ModernStyle.captionSize
            font.weight: Font.DemiBold
        }

        ModernIcon {
            name: "chevron-right"
            size: ModernStyle.smallIconSize
            color: ModernStyle.warning
        }
    }
}
