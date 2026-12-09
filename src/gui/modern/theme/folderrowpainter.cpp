/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "folderrowpainter.h"

#include <QApplication>
#include <QFontMetrics>
#include <QPainter>
#include <QPainterPath>
#include <QStyle>

using namespace Qt::StringLiterals;

namespace OCC::Modern::FolderRowPainter
{

namespace
{
constexpr auto statusIconSize = 24;
constexpr auto statusIconTopOffset = 4;
constexpr auto rowRadius = 10.0;
constexpr auto boxRadius = 8.0;
constexpr auto buttonRadius = 6.0;
constexpr auto progressBarHeight = 6;
constexpr auto optionsGlyphSize = 18;
constexpr auto addGlyphSize = 16;
constexpr auto softTintAlpha = 0.12;
constexpr auto darkSoftTintAlpha = 0.22;

// FolderStatusDelegate draws the alias bold and two points larger; the heights depend on it.
QFont aliasFontFor(const QFont &font)
{
    auto aliasFont = font;
    aliasFont.setBold(true);
    aliasFont.setPointSize(font.pointSize() + 2);
    return aliasFont;
}

QColor tint(QColor color, const bool dark)
{
    color.setAlphaF(static_cast<float>(dark ? darkSoftTintAlpha : softTintAlpha));
    return color;
}

constexpr auto darkLightnessThreshold = 128;

bool isDark(const SettingsStyle::Palette &palette)
{
    return palette.window.lightness() < darkLightnessThreshold;
}
}

int rootFolderHeightWithoutMessages(const QFont &font)
{
    const QFontMetrics fm(font);
    const QFontMetrics aliasFm(aliasFontFor(font));
    const auto aliasMargin = aliasFm.height() / 2;
    const auto margin = fm.height() / 4;
    return aliasMargin + aliasFm.height() + margin + fm.height() + margin + fm.height() + margin;
}

void paintRootFolder(QPainter *painter,
                     const QStyleOptionViewItem &option,
                     const RootFolderRow &row,
                     const QRect &optionsButtonRect,
                     const bool optionsButtonHovered,
                     const SettingsStyle::Palette &palette)
{
    const auto dark = isDark(palette);
    const auto aliasFont = aliasFontFor(option.font);
    const auto subFont = option.font;
    auto captionFont = subFont;
    captionFont.setPointSizeF(subFont.pointSizeF() - 1);

    const QFontMetrics subFm(subFont);
    const QFontMetrics aliasFm(aliasFont);
    const auto aliasMargin = aliasFm.height() / 2;
    const auto margin = subFm.height() / 4;
    const auto direction = option.direction;
    const auto &bounds = option.rect;

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);

    // Row background: a soft card on hover or selection.
    const auto hovered = option.state & QStyle::State_MouseOver;
    const auto selected = option.state & QStyle::State_Selected;
    if (hovered || selected) {
        painter->setPen(Qt::NoPen);
        painter->setBrush(selected ? palette.accentSoft : palette.hover);
        painter->drawRoundedRect(QRectF(bounds).adjusted(0.5, 0.5, -0.5, -0.5), rowRadius, rowRadius);
    }

    auto iconRect = QRect(bounds.left() + aliasMargin, bounds.top() + aliasMargin + statusIconTopOffset, statusIconSize, statusIconSize);
    const auto nextToIcon = iconRect.right() + aliasMargin;

    auto aliasRect = QRect(nextToIcon, bounds.top() + aliasMargin, 0, aliasFm.height());
    aliasRect.setRight(bounds.right() - aliasMargin - optionsButtonRect.width() - margin);
    auto syncTextRect = aliasRect;
    syncTextRect.setTop(aliasRect.bottom() + margin);
    syncTextRect.setHeight(subFm.height());
    auto pathRect = syncTextRect;
    pathRect.setTop(syncTextRect.bottom() + margin);
    pathRect.setHeight(subFm.height());

    row.statusIcon.paint(painter, QStyle::visualRect(direction, bounds, iconRect), Qt::AlignCenter, row.connected ? QIcon::Normal : QIcon::Disabled);

    painter->setFont(aliasFont);
    painter->setPen(row.connected ? palette.text : palette.textSecondary);
    painter->drawText(QStyle::visualRect(direction, bounds, aliasRect),
                      Qt::AlignLeft | Qt::AlignVCenter,
                      aliasFm.elidedText(row.alias, Qt::ElideRight, aliasRect.width()));

    const auto showProgress = !row.overallProgress.isEmpty() || !row.itemProgress.isEmpty();
    if (showProgress) {
        const auto barRect = QRect(nextToIcon, syncTextRect.top() + (syncTextRect.height() - progressBarHeight) / 2, syncTextRect.width(), progressBarHeight);
        const auto visualBar = QRectF(QStyle::visualRect(direction, bounds, barRect));
        painter->setPen(Qt::NoPen);
        painter->setBrush(palette.border);
        painter->drawRoundedRect(visualBar, progressBarHeight / 2.0, progressBarHeight / 2.0);
        auto filled = visualBar;
        filled.setWidth(visualBar.width() * qBound(0, row.overallPercent, 100) / 100.0);
        if (direction == Qt::RightToLeft) {
            filled.moveRight(visualBar.right());
        }
        painter->setBrush(palette.accent);
        painter->drawRoundedRect(filled, progressBarHeight / 2.0, progressBarHeight / 2.0);

        const auto progressText = !row.itemProgress.isEmpty() ? row.itemProgress : row.syncText;
        painter->setFont(captionFont);
        painter->setPen(palette.textSecondary);
        painter->drawText(QStyle::visualRect(direction, bounds, pathRect),
                          Qt::AlignLeft | Qt::AlignVCenter,
                          QFontMetrics(captionFont).elidedText(progressText, Qt::ElideMiddle, pathRect.width()));
    } else {
        painter->setFont(subFont);
        painter->setPen(palette.textSecondary);
        painter->drawText(QStyle::visualRect(direction, bounds, syncTextRect),
                          Qt::AlignLeft | Qt::AlignVCenter,
                          subFm.elidedText(row.syncText, Qt::ElideRight, syncTextRect.width()));
        painter->drawText(QStyle::visualRect(direction, bounds, pathRect),
                          Qt::AlignLeft | Qt::AlignVCenter,
                          subFm.elidedText(row.localPath, Qt::ElideMiddle, pathRect.width()));
    }

    // Message boxes, with the same heights as FolderStatusDelegate::sizeHint() reserves.
    auto boxTop = pathRect.bottom() + margin;
    const auto drawMessages = [&](const QStringList &texts, const QColor &accent) {
        auto rect = QRect(iconRect.left(), boxTop, 0, 0);
        rect.setRight(bounds.right() - margin);
        const auto innerWidth = qMax(1, rect.width() - 2 * margin);
        auto heights = QList<int>{};
        auto total = 0;
        for (const auto &text : texts) {
            const auto height = subFm.boundingRect(QRect(0, 0, innerWidth, 0), Qt::TextWordWrap, text).height();
            heights.append(height);
            total += height;
        }
        rect.setHeight(total + 2 * margin);

        const auto visualRect = QRectF(QStyle::visualRect(direction, bounds, rect));
        painter->setPen(QPen(tint(accent, dark).lighter(dark ? 100 : 90), 1.0));
        painter->setBrush(tint(accent, dark));
        painter->drawRoundedRect(visualRect.adjusted(0.5, 0.5, -0.5, -0.5), boxRadius, boxRadius);

        painter->setFont(subFont);
        painter->setPen(palette.text);
        auto textRect = QRect(rect.left() + margin, rect.top() + margin, innerWidth, 0);
        for (auto i = 0; i < texts.size(); ++i) {
            textRect.setHeight(heights.at(i));
            painter->drawText(QStyle::visualRect(direction, bounds, textRect), Qt::AlignLeft | Qt::TextWordWrap, texts.at(i));
            textRect.translate(0, heights.at(i));
        }
        boxTop = rect.bottom() + margin;
    };

    if (!row.conflicts.isEmpty()) {
        drawMessages(row.conflicts, QColor(u"#e09a12"_s));
    }
    if (!row.errors.isEmpty()) {
        drawMessages(row.errors, QColor(u"#e5484d"_s));
    }
    if (row.needsSandboxAccess) {
        QStyleOptionButton button;
        static_cast<QStyleOption &>(button) = option;
        button.state |= QStyle::State_Raised;
        button.text = row.sandboxButtonText;
        const QFontMetrics buttonFm(qApp->font("QPushButton"));
        const auto size = QApplication::style()->sizeFromContents(QStyle::CT_PushButton, &button, buttonFm.size(Qt::TextSingleLine, button.text));
        const auto buttonRect = QRect(iconRect.left(), boxTop, size.width(), size.height());
        button.rect = QStyle::visualRect(direction, bounds, buttonRect);
        painter->save();
        painter->setFont(qApp->font("QPushButton"));
        QApplication::style()->drawControl(QStyle::CE_PushButton, &button, painter, option.widget);
        painter->restore();
        boxTop = buttonRect.bottom() + margin;
    }
    if (!row.infos.isEmpty()) {
        drawMessages(row.infos, palette.accent);
    }

    // Options button: a round hover target with the "more" glyph.
    if (optionsButtonHovered) {
        painter->setPen(Qt::NoPen);
        painter->setBrush(palette.pressed);
        const auto diameter = qMin(optionsButtonRect.width(), optionsButtonRect.height());
        painter->drawEllipse(
            QRectF(optionsButtonRect.center().x() - diameter / 2.0 + 0.5, optionsButtonRect.center().y() - diameter / 2.0 + 0.5, diameter, diameter));
    }
    const auto more = SettingsStyle::icon(u"more"_s, palette.textSecondary, optionsGlyphSize, optionsGlyphSize);
    more.paint(painter, optionsButtonRect, Qt::AlignCenter);

    painter->restore();
}

void paintAddButton(QPainter *painter,
                    const QStyleOptionViewItem &option,
                    const QRect &buttonRect,
                    const QString &text,
                    const bool pressed,
                    const SettingsStyle::Palette &palette)
{
    const auto enabled = option.state & QStyle::State_Enabled;
    const auto hovered = enabled && (option.state & QStyle::State_MouseOver);
    const auto font = qApp->font("QPushButton");
    const QFontMetrics fm(font);

    const auto contentWidth = addGlyphSize + fm.height() / 2 + fm.horizontalAdvance(text);
    auto rect = QRectF(buttonRect);
    rect.setWidth(qMax(rect.width(), static_cast<qreal>(contentWidth + 2 * fm.height())));

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setPen(QPen(enabled ? palette.accent : palette.border, 1.0));
    painter->setBrush(pressed && hovered ? palette.pressed : hovered ? palette.accentSoft : palette.card);
    painter->drawRoundedRect(rect.adjusted(0.5, 0.5, -0.5, -0.5), buttonRadius, buttonRadius);

    const auto color = enabled ? palette.accentText : palette.textDisabled;
    const auto glyph = SettingsStyle::icon(u"add"_s, color, addGlyphSize, addGlyphSize);
    const auto left = rect.center().x() - contentWidth / 2.0;
    glyph.paint(painter, QRect(qRound(left), qRound(rect.center().y() - addGlyphSize / 2.0), addGlyphSize, addGlyphSize));

    auto textFont = font;
    textFont.setWeight(QFont::DemiBold);
    painter->setFont(textFont);
    painter->setPen(color);
    painter->drawText(QRectF(left + addGlyphSize + fm.height() / 2.0, rect.top(), fm.horizontalAdvance(text) + fm.height(), rect.height()),
                      Qt::AlignLeft | Qt::AlignVCenter,
                      text);
    painter->restore();
}

}
