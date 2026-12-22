/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "dialogstyle.h"

#include "theme.h"

#include <QApplication>
#include <QDialog>
#include <QEvent>
#include <QMessageBox>

using namespace Qt::StringLiterals;

namespace OCC::Modern::DialogStyle
{

namespace
{
constexpr auto settingsDialogName = "Settings";
constexpr auto settingsScope = "#Settings ";
constexpr auto messageIconSize = 32;
constexpr auto iconReplacedProperty = "modernMessageIconReplaced";

QString rgba(const QColor &color)
{
    return u"rgba(%1, %2, %3, %4)"_s.arg(color.red()).arg(color.green()).arg(color.blue()).arg(color.alpha());
}

void replaceMessageIcon(QMessageBox *box, const SettingsStyle::Palette &palette)
{
    // setIconPixmap() turns icon() into NoIcon, so the original kind is remembered on the box.
    auto kind = box->property(iconReplacedProperty).toInt();
    if (kind == QMessageBox::NoIcon) {
        kind = box->icon();
        box->setProperty(iconReplacedProperty, kind);
    }

    auto name = QString{};
    auto color = palette.accent;
    switch (kind) {
    case QMessageBox::Information:
        name = u"info"_s;
        break;
    case QMessageBox::Question:
        name = u"help"_s;
        break;
    case QMessageBox::Warning:
        name = u"alert"_s;
        color = QColor(u"#e09a12"_s);
        break;
    case QMessageBox::Critical:
        name = u"status-error"_s;
        color = QColor(u"#e5484d"_s);
        break;
    default:
        return;
    }
    box->setIconPixmap(SettingsStyle::icon(name, color, messageIconSize, messageIconSize).pixmap(messageIconSize, messageIconSize));
}
}

QString styleSheet(const SettingsStyle::Palette &palette, const SettingsStyle::ControlImages &images)
{
    // %1 window, %2 card, %3 border, %4 divider, %5 text, %6 secondary text, %7 accent, %8 hover, %9 selection
    const auto dialogRules =
        uR"(
QDialog { background: %1; color: %5; }

QPushButton {
    background: %2;
    color: %5;
    border: 1px solid %3;
    border-radius: 6px;
    padding: 6px 14px;
    min-height: 18px;
    min-width: 64px;
}
QPushButton:hover { background: %8; }
QPushButton:pressed { background: %4; }
QPushButton:disabled { color: %6; }
QPushButton:default { background: %7; border-color: %7; color: #ffffff; }
QPushButton:default:hover { background: %7; border-color: %5; }

QTableView, QTableWidget, QListView, QListWidget, QTreeView, QTreeWidget, QTextBrowser, QPlainTextEdit, QTextEdit {
    background: %2;
    color: %5;
    border: 1px solid %3;
    border-radius: 6px;
    gridline-color: %4;
    selection-background-color: %9;
    selection-color: %5;
    outline: 0px;
}
QHeaderView::section {
    background: %2;
    color: %6;
    border: none;
    border-bottom: 1px solid %4;
    padding: 4px 8px;
    font-weight: 600;
}

QScrollBar:vertical { background: transparent; width: 10px; margin: 2px; }
QScrollBar::handle:vertical { background: %6; border-radius: 3px; min-height: 32px; margin: 0px 2px; }
QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0px; }
QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: transparent; }
)"_s.arg(rgba(palette.window),
         rgba(palette.card),
         rgba(palette.border),
         rgba(palette.divider),
         rgba(palette.text),
         rgba(palette.textSecondary),
         rgba(palette.accent),
         rgba(palette.hover),
         rgba(palette.accentSoft));

    auto inputRules = SettingsStyle::inputStyleSheet(palette, images);
    inputRules.remove(QString::fromLatin1(settingsScope));
    return dialogRules + inputRules;
}

void apply(QDialog *dialog)
{
    if (!dialog || dialog->objectName() == QLatin1String(settingsDialogName)) {
        return;
    }
    const auto palette = SettingsStyle::paletteFor(QApplication::palette(), Theme::instance()->wizardHeaderBackgroundColor());
    const auto sheet = styleSheet(palette, SettingsStyle::controlImagesFor(palette));
    if (dialog->styleSheet() != sheet) {
        dialog->setStyleSheet(sheet);
    }
    if (const auto box = qobject_cast<QMessageBox *>(dialog)) {
        replaceMessageIcon(box, palette);
    }
}

void applyLinkColor()
{
    // Rich text labels take their link color from the application palette when their text is parsed,
    // so only the application palette can give links the accent color. Only the link roles are set,
    // so the rest of the palette keeps following the system theme.
    const auto palette = SettingsStyle::paletteFor(QGuiApplication::palette(), Theme::instance()->wizardHeaderBackgroundColor());
    if (QGuiApplication::palette().color(QPalette::Link) == palette.accentText
        && QGuiApplication::palette().color(QPalette::LinkVisited) == palette.accentText) {
        return;
    }
    // A copy keeps the resolve mask: roles nobody set still follow the system theme, roles someone set stay set.
    auto linkPalette = QGuiApplication::palette();
    linkPalette.setColor(QPalette::Link, palette.accentText);
    linkPalette.setColor(QPalette::LinkVisited, palette.accentText);
    QApplication::setPalette(linkPalette);
}

void install(QApplication *application)
{
    applyLinkColor();
    application->installEventFilter(new DialogStyler(application));
}

bool DialogStyler::eventFilter(QObject *watched, QEvent *event)
{
    // Show is sent once per opening, far less often than Polish; restyling then also picks up a dark mode switch.
    if (event->type() == QEvent::ApplicationPaletteChange && watched == QCoreApplication::instance()) {
        // A light/dark switch replaces the palette; setting the link color again sends one more change, which stops here.
        applyLinkColor();
    }
    if (event->type() == QEvent::Show) {
        if (const auto dialog = qobject_cast<QDialog *>(watched)) {
            apply(dialog);
        }
    }
    return QObject::eventFilter(watched, event);
}

}
