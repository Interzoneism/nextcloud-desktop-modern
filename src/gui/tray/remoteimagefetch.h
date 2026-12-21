/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#pragma once

#include "accountfwd.h"

#include <QByteArray>
#include <QObject>
#include <QSharedPointer>
#include <QUrl>

class QNetworkAccessManager;

namespace OCC
{

/**
 * @brief Downloads one image for an image response that may live in another thread.
 *
 * The fetch lives in the thread of the account's network access manager and owns itself: it
 * deletes itself after emitting fetched(). A receiver that connects to fetched() before start()
 * can be destroyed at any time; Qt then drops the queued result instead of delivering it.
 */
class RemoteImageFetch : public QObject
{
    Q_OBJECT

public:
    RemoteImageFetch(AccountPtr account, const QUrl &url);

    /** @brief Moves the fetch to the network thread and sends the request there. */
    void startInNetworkThread();

Q_SIGNALS:
    /** @brief The body of the response, which is empty when the request failed. */
    void fetched(const QByteArray &body);

private:
    void start();

    AccountPtr _account;
    // Keeps the manager alive while the request runs: Account::resetNetworkAccessManager() deletes
    // the old manager, and with it every reply it still owns.
    QSharedPointer<QNetworkAccessManager> _networkAccessManager;
    QUrl _url;
};

}
