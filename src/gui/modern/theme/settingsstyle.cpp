/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "settingsstyle.h"

#include "accountmanager.h"
#include "modern/theme/moderniconprovider.h"
#include "theme.h"

#include <QAbstractButton>
#include <QAction>
#include <QDialog>
#include <QGuiApplication>
#include <QHash>
#include <QPainter>
#include <QPixmap>
#include <QPointer>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>

using namespace Qt::StringLiterals;

namespace OCC::Modern::SettingsStyle
{

namespace
{
constexpr auto navigationIconSize = 32;
constexpr auto navigationGlyphSize = 20;
constexpr auto buttonIconSize = 16;
constexpr auto darkWindowLightnessThreshold = 128;
constexpr auto iconsAppliedProperty = "modernSettingsIconsHooked";

QString rgba(const QColor &color)
{
    return u"rgba(%1, %2, %3, %4)"_s.arg(color.red()).arg(color.green()).arg(color.blue()).arg(color.alpha());
}

QColor withAlpha(QColor color, const double alpha)
{
    color.setAlphaF(static_cast<float>(alpha));
    return color;
}

void applyIcons(QDialog *dialog)
{
    const auto palette = paletteFor(QGuiApplication::palette(), Theme::instance()->wizardHeaderBackgroundColor());

    const auto toolButtons = dialog->findChildren<QToolButton *>();
    for (const auto button : toolButtons) {
        const auto action = button->defaultAction();
        if (!action) {
            continue;
        }
        const auto iconName = iconNameForUpstreamIcon(action->property("iconPath").toString());
        if (iconName.isEmpty()) {
            continue;
        }
        const auto color = action->isChecked() ? palette.accentText : palette.textSecondary;
        const auto modernIcon = icon(iconName, color, navigationIconSize, navigationGlyphSize);
        action->setIcon(modernIcon);
        button->setIcon(modernIcon);
    }

    const auto buttons = dialog->findChildren<QAbstractButton *>();
    for (const auto button : buttons) {
        const auto iconName = iconNameForButton(button->objectName());
        if (!iconName.isEmpty()) {
            button->setIcon(icon(iconName, palette.text, buttonIconSize, buttonIconSize));
        }
    }
}

void scheduleIcons(QDialog *dialog)
{
    QTimer::singleShot(0, dialog, [dialog] {
        applyIcons(dialog);
    });
}
}

Palette paletteFor(const QPalette &systemPalette, const QColor &accent)
{
    const auto window = systemPalette.color(QPalette::Window);
    const auto dark = window.lightness() < darkWindowLightnessThreshold;
    if (dark) {
        return {
            .window = window,
            .card = QColor(u"#2b2d31"_s),
            .border = QColor(u"#3a3c41"_s),
            .divider = QColor(u"#2c2e32"_s),
            .text = QColor(u"#f2f3f5"_s),
            .textSecondary = QColor(u"#a7acb4"_s),
            .textDisabled = QColor(u"#5a5e66"_s),
            .hover = QColor(u"#2e3035"_s),
            .pressed = QColor(u"#363840"_s),
            .accent = accent,
            .accentSoft = withAlpha(accent, 0.22),
            .accentText = accent.lighter(145),
        };
    }
    return {
        .window = window,
        .card = QColor(u"#ffffff"_s),
        .border = QColor(u"#e4e7eb"_s),
        .divider = QColor(u"#eceef1"_s),
        .text = QColor(u"#16181b"_s),
        .textSecondary = QColor(u"#5c636e"_s),
        .textDisabled = QColor(u"#b6bbc2"_s),
        .hover = QColor(u"#eceef2"_s),
        .pressed = QColor(u"#e2e5ea"_s),
        .accent = accent,
        .accentSoft = withAlpha(accent, 0.10),
        .accentText = accent,
    };
}

QString dialogStyleSheet(const Palette &palette)
{
    // %1 window, %2 card, %3 border, %4 divider, %5 text, %6 secondary text, %7 disabled text, %8 hover, %9 pressed
    return uR"(
#Settings { background: %1; color: %5; }
#settings_navigation_scroll { background: %1; border: none; padding: 0px; }
#settings_navigation { background: transparent; border: none; padding: 0px; }
#settings_content, #settings_content_scroll { background: transparent; border: none; }

#generalGroupBox, #fileProviderGroupBox, #notificationsGroupBox, #advancedGroupBox, #syncBehaviorGroupBox,
#advancedActionsGroupBox, #aboutAndUpdatesGroupBox, #updatesGroupBox,
#accountShortcutsPanel, #accountStatusPanel, #encryptionPanel, #syncFoldersPanel, #connectionSettingsPanel,
#fileProviderMaintenancePanel, #accountActionsPanel {
    background: %2;
    border: 1px solid %3;
    border-radius: 10px;
    margin: 0px;
    padding: 8px;
}
#generalGroupBox QLabel, #fileProviderGroupBox QLabel, #notificationsGroupBox QLabel, #advancedGroupBox QLabel,
#syncBehaviorGroupBox QLabel, #advancedActionsGroupBox QLabel, #aboutAndUpdatesGroupBox QLabel, #updatesGroupBox QLabel {
    margin: 0px;
    padding: 0px;
}
#syncFoldersPanelTitle, #connectionSettingsPanelTitle { font-size: 15px; font-weight: 600; color: %5; padding: 4px 4px 8px 4px; }
#accountActionsDescription, #fileProviderMaintenanceDescription { color: %6; }

#advancedGroupBox QSpinBox, #updatesGroupBox QComboBox { min-height: 18px; max-height: 20px; }

#startupSeparator, #serverNotificationsSeparator, #chatNotificationsSeparator,
#callNotificationsSeparator, #existingFolderLimitSeparator,
#stopExistingFolderNowBigSyncSeparator, #remotePollIntervalSeparator,
#moveFilesToTrashSeparator, #showInExplorerNavigationPaneSeparator,
#updateControlsSeparator {
    color: %4;
    background: %4;
    border: none;
    min-height: 1px;
    max-height: 1px;
}

#Settings QPushButton {
    background: %2;
    color: %5;
    border: 1px solid %3;
    border-radius: 6px;
    padding: 6px 14px;
    min-height: 18px;
}
#Settings QPushButton:hover { background: %8; }
#Settings QPushButton:pressed { background: %9; }
#Settings QPushButton:disabled { color: %7; }
#activitiesShortcutButton, #userStatusShortcutButton, #assistantShortcutButton, #searchShortcutButton {
    padding: 8px 14px;
    text-align: center;
}

#Settings QTreeView { background: transparent; border: none; }

#Settings QScrollBar:vertical { background: transparent; width: 10px; margin: 2px; }
#Settings QScrollBar::handle:vertical { background: %6; border-radius: 3px; min-height: 32px; margin: 0px 2px; }
#Settings QScrollBar::add-line:vertical, #Settings QScrollBar::sub-line:vertical { height: 0px; }
#Settings QScrollBar::add-page:vertical, #Settings QScrollBar::sub-page:vertical { background: transparent; }
)"_s.arg(rgba(palette.window),
         rgba(palette.card),
         rgba(palette.border),
         rgba(palette.divider),
         rgba(palette.text),
         rgba(palette.textSecondary),
         rgba(palette.textDisabled),
         rgba(palette.hover),
         rgba(palette.pressed));
}

QString navigationStyleSheet(const Palette &palette)
{
    // %1 text, %2 hover, %3 pressed, %4 selected background, %5 selected text
    return uR"(
QToolBar { background: transparent; margin: 0px; padding: 0px; border: none; spacing: 2px; }
QToolBar QToolBarExtension { padding: 0px; }
QToolBar QToolButton {
    background: transparent;
    color: %1;
    border: none;
    border-radius: 8px;
    margin: 0px;
    padding: 6px 8px;
    font-size: 13px;
}
QToolBar QToolButton:hover { background: %2; }
QToolBar QToolButton:pressed { background: %3; }
QToolBar QToolButton:checked { background: %4; color: %5; font-weight: 600; }
)"_s.arg(rgba(palette.text), rgba(palette.hover), rgba(palette.pressed), rgba(palette.accentSoft), rgba(palette.accentText));
}

QString iconNameForUpstreamIcon(const QString &upstreamIconPath)
{
    static const auto icons = QHash<QString, QString>{
        {u":/client/theme/add.svg"_s, u"person-add"_s},
        {u":/client/theme/settings.svg"_s, u"settings"_s},
        {u":/client/theme/advanced.svg"_s, u"wrench"_s},
        {u":/client/theme/info.svg"_s, u"info"_s},
    };
    return icons.value(upstreamIconPath);
}

QString iconNameForButton(const QString &objectName)
{
    static const auto icons = QHash<QString, QString>{
        {u"activitiesShortcutButton"_s, u"history"_s},
        {u"userStatusShortcutButton"_s, u"person-status"_s},
        {u"assistantShortcutButton"_s, u"sparkle"_s},
        {u"searchShortcutButton"_s, u"search"_s},
    };
    return icons.value(objectName);
}

QIcon icon(const QString &iconName, const QColor &color, const int iconSize, const int glyphSize)
{
    auto result = QIcon{};
    for (const auto scale : {1, 2}) {
        const auto glyph = ModernIconProvider::renderIcon(iconName, color, QSize(glyphSize, glyphSize) * scale);
        if (glyph.isNull()) {
            return {};
        }

        QPixmap pixmap(QSize(iconSize, iconSize) * scale);
        pixmap.fill(Qt::transparent);
        QPainter painter(&pixmap);
        const auto offset = (iconSize - glyphSize) * scale / 2;
        painter.drawImage(QPoint(offset, offset), glyph);
        painter.end();

        pixmap.setDevicePixelRatio(scale);
        result.addPixmap(pixmap, QIcon::Normal, QIcon::Off);
    }
    return result;
}

void apply(QDialog *dialog)
{
    if (!dialog) {
        return;
    }

    const auto palette = paletteFor(QGuiApplication::palette(), Theme::instance()->wizardHeaderBackgroundColor());

#ifdef Q_OS_WIN
    auto font = dialog->font();
    font.setFamily(u"Segoe UI Variable Text"_s);
    dialog->setFont(font);
#endif

    dialog->setStyleSheet(dialogStyleSheet(palette));
    const auto toolBars = dialog->findChildren<QToolBar *>();
    for (const auto toolBar : toolBars) {
        toolBar->setStyleSheet(navigationStyleSheet(palette));
    }

    applyIcons(dialog);
    scheduleIcons(dialog);

    if (!dialog->property(iconsAppliedProperty).toBool()) {
        dialog->setProperty(iconsAppliedProperty, true);
        const auto dialogPointer = QPointer<QDialog>(dialog);
        QObject::connect(AccountManager::instance(), &AccountManager::accountAdded, dialog, [dialogPointer] {
            if (dialogPointer) {
                scheduleIcons(dialogPointer);
            }
        });
        const auto toolButtons = dialog->findChildren<QToolButton *>();
        for (const auto button : toolButtons) {
            const auto action = button->defaultAction();
            if (!action || iconNameForUpstreamIcon(action->property("iconPath").toString()).isEmpty()) {
                continue;
            }
            // The selected page's icon takes the accent color.
            QObject::connect(action, &QAction::toggled, dialog, [dialogPointer] {
                if (dialogPointer) {
                    applyIcons(dialogPointer);
                }
            });
        }
    }
}

}
