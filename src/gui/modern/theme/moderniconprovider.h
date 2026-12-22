/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#pragma once

#include <QQuickImageProvider>

namespace OCC::Modern
{

/**
 * Serves the modern UI's monochrome icons in any color.
 *
 * QML asks for "image://modern-icon/<name>/<color>", for example "image://modern-icon/settings/#1a1d21".
 * <name> is a file in :/modern/icons without the .svg suffix; <color> is any color QColor understands.
 */
class ModernIconProvider : public QQuickImageProvider
{
public:
    static constexpr auto providerId = "modern-icon";

    ModernIconProvider();

    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override;

    /// Renders an icon from :/modern/icons; returns a null image for an unknown name or color.
    static QImage renderIcon(const QString &name, const QColor &color, const QSize &size);
};

}
