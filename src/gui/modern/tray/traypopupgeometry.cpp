/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "traypopupgeometry.h"

#include <QtGlobal>

#include <algorithm>
#include <array>

namespace OCC::Modern
{

TrayPopupGeometry::TaskbarEdge TrayPopupGeometry::taskbarEdge(const QRect &screenGeometry, const QRect &availableGeometry, const QRect &iconGeometry)
{
    if (availableGeometry.bottom() < screenGeometry.bottom()) {
        return TaskbarEdge::Bottom;
    }
    if (availableGeometry.top() > screenGeometry.top()) {
        return TaskbarEdge::Top;
    }
    if (availableGeometry.left() > screenGeometry.left()) {
        return TaskbarEdge::Left;
    }
    if (availableGeometry.right() < screenGeometry.right()) {
        return TaskbarEdge::Right;
    }
    if (!iconGeometry.isValid()) {
        return TaskbarEdge::Bottom;
    }

    const auto center = iconGeometry.center();
    const auto distances = std::array{
        std::pair{screenGeometry.bottom() - center.y(), TaskbarEdge::Bottom},
        std::pair{center.y() - screenGeometry.top(), TaskbarEdge::Top},
        std::pair{center.x() - screenGeometry.left(), TaskbarEdge::Left},
        std::pair{screenGeometry.right() - center.x(), TaskbarEdge::Right},
    };
    return std::min_element(distances.cbegin(),
                            distances.cend(),
                            [](const auto &lhs, const auto &rhs) {
                                return lhs.first < rhs.first;
                            })
        ->second;
}

QPoint TrayPopupGeometry::popupPosition(const QRect &screenGeometry,
                                        const QRect &availableGeometry,
                                        const QRect &iconGeometry,
                                        const QSize &popupSize,
                                        const int margin)
{
    const auto edge = taskbarEdge(screenGeometry, availableGeometry, iconGeometry);
    const auto minX = availableGeometry.left() + margin;
    const auto maxX = qMax(minX, availableGeometry.left() + availableGeometry.width() - margin - popupSize.width());
    const auto minY = availableGeometry.top() + margin;
    const auto maxY = qMax(minY, availableGeometry.top() + availableGeometry.height() - margin - popupSize.height());

    const auto hasIcon = iconGeometry.isValid();
    const auto iconCenter = iconGeometry.center();
    const auto alongX = hasIcon ? std::clamp(iconCenter.x() - popupSize.width() / 2, minX, maxX) : maxX;
    const auto alongY = hasIcon ? std::clamp(iconCenter.y() - popupSize.height() / 2, minY, maxY) : maxY;

    switch (edge) {
    case TaskbarEdge::Bottom:
        return {alongX, maxY};
    case TaskbarEdge::Top:
        return {alongX, minY};
    case TaskbarEdge::Left:
        return {minX, alongY};
    case TaskbarEdge::Right:
        return {maxX, alongY};
    }
    return {maxX, maxY};
}

}
