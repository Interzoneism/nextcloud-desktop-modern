/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

import QtQuick

import "."

// The server's theming logo on its brand color, like the header of the web interface.
// Shows the fallback text instead while the logo is missing or cannot be loaded.
Rectangle {
    id: root

    property url source
    property color brandColor: ModernStyle.accent
    // Server logos are made for the brand color; the client's own logo is drawn on the window background.
    property bool drawnOnBrandColor: true
    property string fallbackText: ""

    readonly property bool logoReady: logo.status === Image.Ready && logo.paintedWidth > 0

    implicitHeight: ModernStyle.logoChipHeight
    implicitWidth: logoReady ? logo.paintedWidth + (drawnOnBrandColor ? 2 * ModernStyle.space2 : 0) : fallback.implicitWidth
    radius: ModernStyle.radiusSmall
    color: logoReady && drawnOnBrandColor ? brandColor : "transparent"

    Image {
        id: logo
        anchors.verticalCenter: parent.verticalCenter
        anchors.horizontalCenter: root.drawnOnBrandColor ? parent.horizontalCenter : undefined
        anchors.left: root.drawnOnBrandColor ? undefined : parent.left
        height: root.drawnOnBrandColor ? ModernStyle.logoHeight : ModernStyle.logoChipHeight - ModernStyle.space1
        width: ModernStyle.logoMaximumWidth
        sourceSize.height: ModernStyle.logoHeight * 2
        fillMode: Image.PreserveAspectFit
        horizontalAlignment: root.drawnOnBrandColor ? Image.AlignHCenter : Image.AlignLeft
        source: root.source
        smooth: true
        visible: root.logoReady
    }

    ModernLabel {
        id: fallback
        anchors.verticalCenter: parent.verticalCenter
        anchors.left: parent.left
        text: root.fallbackText
        font.family: ModernStyle.displayFontFamily
        font.pixelSize: ModernStyle.titleSize
        font.weight: Font.DemiBold
        visible: !root.logoReady
    }
}
