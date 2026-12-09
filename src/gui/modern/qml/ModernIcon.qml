/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

import QtQuick

import "."

// Monochrome icon from the modern icon set, drawn in any color.
Image {
    id: root

    required property string name
    property color color: ModernStyle.textPrimary
    property int size: ModernStyle.iconSize

    width: size
    height: size
    sourceSize.width: size
    sourceSize.height: size
    fillMode: Image.PreserveAspectFit
    source: name === "" ? "" : ModernStyle.icon(name, color)
}
