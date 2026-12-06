/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

pragma Singleton

import QtQuick
import Style

// Layout metrics of the modern tray popup. Colors and font sizes come from Style.
QtObject {
    readonly property int popupWidth: 400
    readonly property int popupHeight: 560
    readonly property int popupRadius: Style.trayWindowRadius
    readonly property int popupBorderWidth: 1

    readonly property int padding: 12
    readonly property int spacing: 8
    readonly property int smallSpacing: 4

    readonly property int avatarSize: 36
    readonly property int iconButtonSize: 32
    readonly property int iconSize: 18
    readonly property int listIconSize: 28
    readonly property int listRowMinimumHeight: 52
    readonly property int tabBarHeight: 36
    readonly property int tabIndicatorHeight: 2
    readonly property int progressBarHeight: 4
    readonly property int alertRadius: 6

    readonly property int titlePixelSize: Style.topLinePixelSize + 1
    readonly property int bodyPixelSize: Style.topLinePixelSize
    readonly property int captionPixelSize: Style.subLinePixelSize

    function iconSource(name, color) {
        return "image://svgimage-custom-color/" + name + "/" + color
    }
}
