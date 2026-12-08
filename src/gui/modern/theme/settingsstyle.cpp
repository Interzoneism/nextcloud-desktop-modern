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
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHash>
#include <QLabel>
#include <QPainter>
#include <QPixmap>
#include <QPointer>
#include <QTemporaryDir>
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
constexpr auto controlImageSize = 12;
constexpr auto highDpiScale = 2;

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

    // Rich text links (such as "Client Push" on the Advanced page) use the label's own link color,
    // which the stylesheet resets to the system blue.
    const auto labels = dialog->findChildren<QLabel *>();
    for (const auto label : labels) {
        if (label->textFormat() == Qt::PlainText || !label->text().contains(u"<a "_s) || label->palette().color(QPalette::Link) == palette.accentText) {
            continue;
        }
        auto labelPalette = label->palette();
        labelPalette.setColor(QPalette::Link, palette.accentText);
        labelPalette.setColor(QPalette::LinkVisited, palette.accentText);
        label->setPalette(labelPalette);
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

ControlImages controlImagesFor(const Palette &palette)
{
    static QTemporaryDir directory;
    if (!directory.isValid()) {
        return {};
    }

    const auto write = [](const QString &name, const QColor &color) {
        const auto baseName = u"%1-%2"_s.arg(name, color.name(QColor::HexArgb).mid(1));
        const auto path = directory.filePath(baseName + u".png"_s);
        if (!QFileInfo::exists(path)) {
            const auto size = QSize(controlImageSize, controlImageSize);
            ModernIconProvider::renderIcon(name, color, size).save(path);
            ModernIconProvider::renderIcon(name, color, size * highDpiScale).save(directory.filePath(baseName + u"@2x.png"_s));
        }
        return QDir::fromNativeSeparators(path);
    };

    const auto onAccent = QColor(Qt::white);
    return {
        .chevronDown = write(u"chevron-down"_s, palette.textSecondary),
        .chevronUp = write(u"chevron-up"_s, palette.textSecondary),
        .checkmark = write(u"checkmark"_s, onAccent),
        .radioDot = write(u"dot"_s, onAccent),
    };
}

QString inputStyleSheet(const Palette &palette, const ControlImages &images)
{
    // %1 card, %2 border, %3 strong border, %4 accent, %5 text, %6 disabled text, %7 window, %8 hover, %9 selection
    const auto colors =
        uR"(
#Settings QDialog { background: %7; color: %5; }

#proxyGroupBox, #downloadBox, #uploadBox {
    background: %1;
    border: 1px solid %2;
    border-radius: 10px;
    margin-top: 28px;
    padding: 8px;
    font-weight: 600;
}
#proxyGroupBox::title, #downloadBox::title, #uploadBox::title {
    subcontrol-origin: margin;
    subcontrol-position: top left;
    left: 4px;
    padding: 0px 0px 6px 0px;
    color: %5;
}
#proxyGroupBox > QWidget, #downloadBox > QWidget, #uploadBox > QWidget { font-weight: 400; }

#Settings QLineEdit, #Settings QSpinBox, #Settings QDoubleSpinBox, #Settings QComboBox {
    background: %1;
    color: %5;
    border: 1px solid %2;
    border-radius: 6px;
    padding: 4px 8px;
    min-height: 20px;
    selection-background-color: %4;
}
#Settings QLineEdit:hover, #Settings QSpinBox:hover, #Settings QDoubleSpinBox:hover, #Settings QComboBox:hover { border-color: %3; }
#Settings QLineEdit:focus, #Settings QSpinBox:focus, #Settings QDoubleSpinBox:focus, #Settings QComboBox:focus { border-color: %4; }
#Settings QLineEdit:disabled, #Settings QSpinBox:disabled, #Settings QDoubleSpinBox:disabled, #Settings QComboBox:disabled {
    background: %7;
    color: %6;
}
#advancedGroupBox QSpinBox, #updatesGroupBox QComboBox { min-height: 20px; max-height: 22px; padding-top: 2px; padding-bottom: 2px; }

#Settings QComboBox { padding-right: 24px; }
#Settings QComboBox::drop-down { subcontrol-origin: padding; subcontrol-position: center right; width: 24px; border: none; }
#Settings QComboBox QAbstractItemView {
    background: %1;
    color: %5;
    border: 1px solid %2;
    padding: 4px;
    outline: 0px;
    selection-background-color: %9;
    selection-color: %5;
}

#Settings QSpinBox, #Settings QDoubleSpinBox { padding-right: 22px; }
#Settings QSpinBox::up-button, #Settings QDoubleSpinBox::up-button,
#Settings QSpinBox::down-button, #Settings QDoubleSpinBox::down-button {
    subcontrol-origin: border;
    width: 20px;
    border: none;
    border-radius: 4px;
    background: transparent;
    margin-right: 2px;
}
#Settings QSpinBox::up-button, #Settings QDoubleSpinBox::up-button { subcontrol-position: top right; margin-top: 2px; }
#Settings QSpinBox::down-button, #Settings QDoubleSpinBox::down-button { subcontrol-position: bottom right; margin-bottom: 2px; }
#Settings QSpinBox::up-button:hover, #Settings QDoubleSpinBox::up-button:hover,
#Settings QSpinBox::down-button:hover, #Settings QDoubleSpinBox::down-button:hover { background: %8; }

#Settings QCheckBox, #Settings QRadioButton { spacing: 8px; color: %5; }
#Settings QCheckBox:disabled, #Settings QRadioButton:disabled { color: %6; }
#Settings QCheckBox::indicator, #Settings QRadioButton::indicator {
    width: 16px;
    height: 16px;
    background: %1;
    border: 1px solid %3;
}
#Settings QCheckBox::indicator { border-radius: 4px; }
#Settings QRadioButton::indicator { border-radius: 9px; }
#Settings QCheckBox::indicator:hover, #Settings QRadioButton::indicator:hover { border-color: %4; }
#Settings QCheckBox::indicator:checked, #Settings QRadioButton::indicator:checked { background: %4; border-color: %4; }
#Settings QCheckBox::indicator:disabled, #Settings QRadioButton::indicator:disabled { background: %7; border-color: %2; }
)"_s.arg(rgba(palette.card),
         rgba(palette.border),
         rgba(palette.textDisabled),
         rgba(palette.accent),
         rgba(palette.text),
         rgba(palette.textDisabled),
         rgba(palette.window),
         rgba(palette.hover),
         rgba(palette.accentSoft));

    if (images.chevronDown.isEmpty()) {
        return colors;
    }

    // %1 chevron down, %2 chevron up, %3 checkmark, %4 radio dot
    const auto arrows =
        uR"(
#Settings QComboBox::down-arrow, #Settings QSpinBox::down-arrow, #Settings QDoubleSpinBox::down-arrow {
    image: url("%1");
    width: 12px;
    height: 12px;
}
#Settings QSpinBox::up-arrow, #Settings QDoubleSpinBox::up-arrow { image: url("%2"); width: 12px; height: 12px; }
#Settings QCheckBox::indicator:checked { image: url("%3"); }
#Settings QRadioButton::indicator:checked { image: url("%4"); }
)"_s.arg(images.chevronDown, images.chevronUp, images.checkmark, images.radioDot);

    return colors + arrows;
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

    dialog->setStyleSheet(dialogStyleSheet(palette) + inputStyleSheet(palette, controlImagesFor(palette)));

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
