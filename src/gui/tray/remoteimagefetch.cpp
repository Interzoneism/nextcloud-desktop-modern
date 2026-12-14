/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "remoteimagefetch.h"

#include "account.h"

#include <QNetworkReply>

using namespace Qt::StringLiterals;

namespace OCC
{

RemoteImageFetch::RemoteImageFetch(AccountPtr account, const QUrl &url)
    : _account(std::move(account))
    , _networkAccessManager(_account->sharedNetworkAccessManager())
    , _url(url)
{
}

void RemoteImageFetch::startInNetworkThread()
{
    moveToThread(_networkAccessManager->thread());
    QMetaObject::invokeMethod(this, &RemoteImageFetch::start, Qt::QueuedConnection);
}

void RemoteImageFetch::start()
{
    const auto reply = _account->sendRawRequest("GET"_ba, _url);
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        Q_EMIT fetched(reply->readAll());
        reply->deleteLater();
        deleteLater();
    });
}

}
