/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

import QtQuick

import "."

// Colored dot with a ring in the window color, for the sync state on the avatar.
Rectangle {
    id: root

    property string state: "ok"

    readonly property color stateColor: ModernStyle.syncStateColor(state)

    width: ModernStyle.statusDotSize
    height: ModernStyle.statusDotSize
    radius: width / 2
    color: ModernStyle.windowBackground

    Rectangle {
        anchors.centerIn: parent
        width: parent.width - 2 * ModernStyle.statusDotRing
        height: width
        radius: width / 2
        color: root.stateColor
    }
}
