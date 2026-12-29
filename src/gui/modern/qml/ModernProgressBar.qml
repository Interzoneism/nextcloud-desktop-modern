/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

import QtQuick
import QtQuick.Controls.Basic

import "."

// Thin progress bar. It pulses while busy, when the work goes on without measurable progress.
ProgressBar {
    id: root

    property bool busy: false

    implicitHeight: ModernStyle.progressBarHeight
    from: 0
    to: 1

    background: Rectangle {
        radius: height / 2
        color: ModernStyle.border
    }

    contentItem: Item {
        Rectangle {
            id: bar
            width: parent.width * root.position
            height: parent.height
            radius: height / 2
            color: ModernStyle.accent

            Behavior on width {
                NumberAnimation {
                    duration: 200
                    easing.type: Easing.OutCubic
                }
            }

            SequentialAnimation on opacity {
                running: root.busy && root.visible
                loops: Animation.Infinite
                onRunningChanged: if (!running) bar.opacity = 1

                NumberAnimation {
                    to: 0.35
                    duration: 900
                    easing.type: Easing.InOutQuad
                }
                NumberAnimation {
                    to: 1
                    duration: 900
                    easing.type: Easing.InOutQuad
                }
            }
        }
    }
}
