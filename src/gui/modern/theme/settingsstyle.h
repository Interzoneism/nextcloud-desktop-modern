/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#pragma once

#include <QColor>
#include <QIcon>
#include <QPalette>
#include <QString>

class QDialog;

namespace OCC::Modern::SettingsStyle
{

/// Colors of the modern Settings window. The window follows the system; cards, text and states match ModernStyle.qml.
struct Palette {
    QColor window;
    QColor card;
    QColor border;
    QColor divider;
    QColor text;
    QColor textSecondary;
    QColor textDisabled;
    QColor hover;
    QColor pressed;
    QColor accent;
    QColor accentSoft;
    QColor accentText;
};

/// Light or dark palette, chosen by the lightness of the system window color.
[[nodiscard]] Palette paletteFor(const QPalette &systemPalette, const QColor &accent);

/// Stylesheet for the settings dialog: soft navigation, rounded cards and buttons.
[[nodiscard]] QString dialogStyleSheet(const Palette &palette);
/// Image files for the input controls; stylesheets can only draw images from files.
struct ControlImages {
    QString chevronDown;
    QString chevronUp;
    QString checkmark;
    QString radioDot;
};

/// Writes the control images in the palette colors (1x and @2x) to a folder that lives as long as the app.
[[nodiscard]] ControlImages controlImagesFor(const Palette &palette);

/// Stylesheet for inputs: line edits, spin boxes, combo boxes, check boxes and radio buttons.
[[nodiscard]] QString inputStyleSheet(const Palette &palette, const ControlImages &images);

/// Stylesheet for the navigation toolbar; it replaces the upstream toolbar stylesheet.
[[nodiscard]] QString navigationStyleSheet(const Palette &palette);

/// Modern icon name replacing an upstream theme icon path, or an empty string when there is none.
[[nodiscard]] QString iconNameForUpstreamIcon(const QString &upstreamIconPath);
/// Modern icon name for a settings button, by its object name, or an empty string when there is none.
[[nodiscard]] QString iconNameForButton(const QString &objectName);

/// Icon of @p iconSize with the glyph of @p iconName drawn in @p color at @p glyphSize, centered.
[[nodiscard]] QIcon icon(const QString &iconName, const QColor &color, int iconSize, int glyphSize);

/**
 * Restyles the settings dialog: font, colors, cards and icons.
 *
 * Called from SettingsDialog::customizeStyle(), so it runs again when the palette or theme changes.
 * Pages reset some of their icons after a theme change or when an account is added,
 * so the icons are swapped again right after those.
 */
void apply(QDialog *dialog);

}
