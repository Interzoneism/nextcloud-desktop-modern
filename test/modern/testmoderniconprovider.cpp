/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "modern/theme/moderniconprovider.h"

#include <QDir>
#include <QTest>

using namespace Qt::StringLiterals;
using OCC::Modern::ModernIconProvider;

class TestModernIconProvider : public QObject
{
    Q_OBJECT

    static bool hasPixelOfColor(const QImage &image, const QColor &color)
    {
        for (auto y = 0; y < image.height(); ++y) {
            for (auto x = 0; x < image.width(); ++x) {
                const auto pixel = image.pixelColor(x, y);
                if (pixel.alpha() == 255 && pixel.rgb() == color.rgb()) {
                    return true;
                }
            }
        }
        return false;
    }

private Q_SLOTS:
    void initTestCase()
    {
        Q_INIT_RESOURCE(modern);
    }

    void rendersIconInRequestedColorAndSize()
    {
        ModernIconProvider provider;
        auto size = QSize{};
        const auto image = provider.requestImage(u"status-ok/#1a8f55"_s, &size, QSize(32, 32));

        QCOMPARE(image.size(), QSize(32, 32));
        QCOMPARE(size, QSize(32, 32));
        QVERIFY(hasPixelOfColor(image, QColor(u"#1a8f55"_s)));
        QVERIFY(!hasPixelOfColor(image, Qt::black));
    }

    void usesDefaultSizeWithoutRequestedSize()
    {
        ModernIconProvider provider;
        auto size = QSize{};
        const auto image = provider.requestImage(u"settings/#ffffff"_s, &size, QSize());

        QVERIFY(!image.isNull());
        QCOMPARE(size, image.size());
        QVERIFY(image.width() > 0);
    }

    void everyBundledIconRenders()
    {
        const auto icons = QDir(u":/modern/icons"_s).entryList({u"*.svg"_s});
        QVERIFY(!icons.isEmpty());
        for (const auto &fileName : icons) {
            const auto name = fileName.chopped(4);
            QVERIFY2(!ModernIconProvider::renderIcon(name, Qt::red, QSize(20, 20)).isNull(), qPrintable(name));
        }
    }

    void rejectsUnknownOrInvalidRequests_data()
    {
        QTest::addColumn<QString>("id");
        QTest::newRow("unknown icon") << u"does-not-exist/#000000"_s;
        QTest::newRow("invalid color") << u"settings/notacolor"_s;
        QTest::newRow("path traversal") << u"../qml/qmldir/#000000"_s;
        QTest::newRow("empty") << QString();
    }

    void rejectsUnknownOrInvalidRequests()
    {
        QFETCH(QString, id);
        ModernIconProvider provider;
        auto size = QSize{};
        QVERIFY(provider.requestImage(id, &size, QSize(20, 20)).isNull());
    }
};

QTEST_MAIN(TestModernIconProvider)
#include "testmoderniconprovider.moc"
