/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "accountmanager.h"
#include "accountstate.h"
#include "logger.h"
#include "syncenginetestutils.h"
#include "tray/asyncimageresponse.h"

#include <QBuffer>
#include <QImage>
#include <QSignalSpy>
#include <QTest>

using namespace Qt::StringLiterals;

class TestAsyncImageResponse : public QObject
{
    Q_OBJECT

private:
    static constexpr auto accountUrl = "http://images.example.com"_L1;
    static constexpr auto replyDelayMs = 50;

    QScopedPointer<FakeQNAM> _fakeQnam;
    OCC::AccountPtr _account;
    QScopedPointer<OCC::AccountState> _accountState;
    int _requestCount = 0;
    QByteArray _imageBody;

private Q_SLOTS:
    void initTestCase()
    {
        OCC::Logger::instance()->setLogFlush(true);
        OCC::Logger::instance()->setLogDebug(true);
        QStandardPaths::setTestModeEnabled(true);

        auto image = QImage{4, 4, QImage::Format_ARGB32};
        image.fill(Qt::red);
        QBuffer buffer(&_imageBody);
        QVERIFY(buffer.open(QIODevice::WriteOnly));
        QVERIFY(image.save(&buffer, "PNG"));

        _fakeQnam.reset(new FakeQNAM({}));
        _fakeQnam->setOverride([this](QNetworkAccessManager::Operation operation, const QNetworkRequest &request, QIODevice *) -> QNetworkReply * {
            ++_requestCount;
            return new FakePayloadReply(operation, request, _imageBody, replyDelayMs, _fakeQnam.data());
        });
        _account = OCC::Account::create();
        _account->setCredentials(new FakeCredentials{_fakeQnam.data()});
        _account->setUrl(QUrl{accountUrl});
        _accountState.reset(new OCC::AccountState(_account));
        OCC::AccountManager::instance()->addAccount(_account);
    }

    void cleanupTestCase()
    {
        OCC::AccountManager::instance()->deleteAccount(_accountState.data());
    }

    void init()
    {
        _requestCount = 0;
    }

    void testRemoteImageIsDelivered()
    {
        const auto response = std::make_unique<AsyncImageResponse>(accountUrl + "/avatar.png"_L1, QSize{4, 4});
        QSignalSpy finished(response.get(), &QQuickImageResponse::finished);

        QVERIFY(finished.wait());
        QCOMPARE(_requestCount, 1);
        const auto texture = std::unique_ptr<QQuickTextureFactory>(response->textureFactory());
        QCOMPARE(texture->image().size(), QSize(4, 4));
        QCOMPARE(texture->image().pixelColor(0, 0), QColor(Qt::red));
    }

    void testResponseDestroyedBeforeTheRequestIsSent()
    {
        auto response = std::make_unique<AsyncImageResponse>(accountUrl + "/avatar.png"_L1, QSize{4, 4});
        response.reset();

        // The request is still sent from the network thread and its result is dropped.
        QTRY_COMPARE(_requestCount, 1);
        QTest::qWait(replyDelayMs * 4);
    }

    void testResponseDestroyedWhileTheRequestRuns()
    {
        auto response = std::make_unique<AsyncImageResponse>(accountUrl + "/avatar.png"_L1, QSize{4, 4});
        QTRY_COMPARE(_requestCount, 1);
        response.reset();

        QTest::qWait(replyDelayMs * 4);
    }

    void testResponseOutsideAnyAccountFinishesWithoutRequest()
    {
        const auto response = std::make_unique<AsyncImageResponse>(u"https://elsewhere.example.com/avatar.png"_s, QSize{4, 4});

        QCOMPARE(_requestCount, 0);
        const auto texture = std::unique_ptr<QQuickTextureFactory>(response->textureFactory());
        QVERIFY(!texture);
    }
};

QTEST_MAIN(TestAsyncImageResponse)
#include "testasyncimageresponse.moc"
