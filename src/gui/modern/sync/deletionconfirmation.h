/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#pragma once

#include "syncfileitem.h"

#include <QCoreApplication>
#include <QStringList>

class QMessageBox;

namespace OCC::Modern
{

/**
 * @brief Adds the list of affected items to the dialog that asks before a sync removes many files.
 */
class DeletionConfirmation
{
    Q_DECLARE_TR_FUNCTIONS(DeletionConfirmation)

public:
    /** Items listed in full before the list is cut short. */
    static constexpr auto maxListedItems = 500;

    /** @brief Explains where removed files go and lists @p paths in the dialog's details. */
    static void describe(QMessageBox *messageBox, SyncFileItem::Direction direction, const QStringList &paths);

    /** @brief The details text for @p paths: one path per line, cut after maxListedItems. */
    [[nodiscard]] static QString detailsText(const QStringList &paths);
};

}
