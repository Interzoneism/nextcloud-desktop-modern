/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "moderniconprovider.h"

#include <QFile>
#include <QPainter>
#include <QSvgRenderer>

using namespace Qt::StringLiterals;

namespace OCC::Modern
{

namespace
{
constexpr auto defaultIconSize = 20;
}

ModernIconProvider::ModernIconProvider()
    : QQuickImageProvider(QQuickImageProvider::Image)
{
}

QImage ModernIconProvider::requestImage(const QString &id, QSize *size, const QSize &requestedSize)
{
    // The color may start with '#', which QML keeps in the id; a name never contains '/'.
    const auto separator = id.indexOf(u'/');
    const auto name = separator < 0 ? id : id.left(separator);
    const auto color = separator < 0 ? QColor(Qt::black) : QColor(id.mid(separator + 1));

    const auto targetSize = requestedSize.isValid() && !requestedSize.isEmpty() ? requestedSize : QSize(defaultIconSize, defaultIconSize);
    auto image = renderIcon(name, color, targetSize);
    if (size) {
        *size = image.size();
    }
    return image;
}

QImage ModernIconProvider::renderIcon(const QString &name, const QColor &color, const QSize &size)
{
    if (name.isEmpty() || name.contains(u'.') || !color.isValid() || size.isEmpty()) {
        return {};
    }

    QFile file(u":/modern/icons/"_s + name + u".svg"_s);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }

    // The icons are drawn with the default fill, so setting it on the root element recolors the whole icon.
    auto svg = file.readAll();
    const QByteArray fill = "<svg fill=\"" + color.name(QColor::HexRgb).toLatin1() + "\" fill-opacity=\"" + QByteArray::number(color.alphaF(), 'f', 3) + "\" ";
    svg.replace("<svg ", fill);

    QSvgRenderer renderer(svg);
    if (!renderer.isValid()) {
        return {};
    }

    QImage image(size, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    renderer.render(&painter);
    return image;
}

}
