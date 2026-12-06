/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#pragma once

#include <QPoint>
#include <QRect>
#include <QSize>

namespace OCC::Modern
{

/** @brief Places the tray popup next to the tray icon, on the side of the taskbar. */
class TrayPopupGeometry
{
public:
    enum class TaskbarEdge {
        Bottom,
        Top,
        Left,
        Right,
    };

    /**
     * @brief Finds the taskbar edge from the area it takes away from the screen.
     *
     * An auto-hiding taskbar takes no area; then the screen edge closest to the icon is used,
     * and the bottom edge if the icon position is unknown.
     */
    [[nodiscard]] static TaskbarEdge taskbarEdge(const QRect &screenGeometry, const QRect &availableGeometry, const QRect &iconGeometry);

    /**
     * @brief Top-left position of a popup of @p popupSize.
     *
     * The popup is centred on the icon along the taskbar, kept @p margin away from the taskbar,
     * and clamped into @p availableGeometry. Without a valid icon position it goes into the
     * corner where the notification area usually is.
     */
    [[nodiscard]] static QPoint
    popupPosition(const QRect &screenGeometry, const QRect &availableGeometry, const QRect &iconGeometry, const QSize &popupSize, int margin);
};

}
