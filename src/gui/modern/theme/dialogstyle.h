/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#pragma once

#include "modern/theme/settingsstyle.h"

#include <QObject>
#include <QString>

class QApplication;
class QDialog;

namespace OCC::Modern::DialogStyle
{

/**
 * Stylesheet for a dialog other than Settings (conflicts, ignored files, SSL errors, message boxes):
 * the Settings buttons, inputs and scroll bars, plus tables and an accent default button.
 * It is set on the dialog itself, so its selectors are not scoped.
 */
[[nodiscard]] QString styleSheet(const SettingsStyle::Palette &palette, const SettingsStyle::ControlImages &images);

/// Applies styleSheet() to @p dialog in the current palette; the Settings dialog styles itself and is skipped.
void apply(QDialog *dialog);

/// Sets the application link color to the modern accent; called by install() and again when the palette changes.
void applyLinkColor();

/// Styles every dialog of @p application when it is shown, so no dialog needs its own hook,
/// and gives links the accent color.
void install(QApplication *application);

/// Watches the application for dialogs being shown; created by install().
class DialogStyler : public QObject
{
    Q_OBJECT

public:
    using QObject::QObject;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
};

}
