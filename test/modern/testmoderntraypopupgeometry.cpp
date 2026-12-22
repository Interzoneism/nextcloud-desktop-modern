/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "modern/tray/traypopupgeometry.h"

#include <QTest>

using OCC::Modern::TrayPopupGeometry;
using TaskbarEdge = OCC::Modern::TrayPopupGeometry::TaskbarEdge;

Q_DECLARE_METATYPE(OCC::Modern::TrayPopupGeometry::TaskbarEdge)

namespace
{
const auto screen = QRect(0, 0, 1920, 1080);
const auto popupSize = QSize(400, 560);
constexpr auto margin = 8;
}

class TestModernTrayPopupGeometry : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void taskbarEdge_data()
    {
        QTest::addColumn<QRect>("available");
        QTest::addColumn<QRect>("icon");
        QTest::addColumn<TaskbarEdge>("expected");

        QTest::newRow("bottom taskbar") << QRect(0, 0, 1920, 1032) << QRect(1800, 1040, 24, 24) << TaskbarEdge::Bottom;
        QTest::newRow("top taskbar") << QRect(0, 48, 1920, 1032) << QRect(1800, 12, 24, 24) << TaskbarEdge::Top;
        QTest::newRow("left taskbar") << QRect(60, 0, 1860, 1080) << QRect(18, 1000, 24, 24) << TaskbarEdge::Left;
        QTest::newRow("right taskbar") << QRect(0, 0, 1860, 1080) << QRect(1878, 1000, 24, 24) << TaskbarEdge::Right;
        QTest::newRow("auto-hide, icon at bottom") << screen << QRect(1800, 1050, 24, 24) << TaskbarEdge::Bottom;
        QTest::newRow("auto-hide, icon at top") << screen << QRect(1800, 4, 24, 24) << TaskbarEdge::Top;
        QTest::newRow("auto-hide, icon at left") << screen << QRect(4, 500, 24, 24) << TaskbarEdge::Left;
        QTest::newRow("auto-hide, icon at right") << screen << QRect(1892, 500, 24, 24) << TaskbarEdge::Right;
        QTest::newRow("auto-hide, unknown icon") << screen << QRect() << TaskbarEdge::Bottom;
    }

    void taskbarEdge()
    {
        QFETCH(QRect, available);
        QFETCH(QRect, icon);
        QFETCH(TaskbarEdge, expected);

        QCOMPARE(TrayPopupGeometry::taskbarEdge(screen, available, icon), expected);
    }

    void popupPosition_data()
    {
        QTest::addColumn<QRect>("available");
        QTest::addColumn<QRect>("icon");
        QTest::addColumn<QPoint>("expected");

        // Centred on the icon, then clamped so the popup stays margin away from the screen edge.
        // Icons are 25 px wide in centred rows so that QRect::center() is exact.
        QTest::newRow("bottom, icon near right edge") << QRect(0, 0, 1920, 1032) << QRect(1800, 1040, 24, 24)
                                                      << QPoint(1920 - margin - 400, 1032 - margin - 560);
        QTest::newRow("bottom, icon in the middle") << QRect(0, 0, 1920, 1032) << QRect(948, 1040, 25, 25) << QPoint(960 - 200, 1032 - margin - 560);
        QTest::newRow("top, icon near right edge") << QRect(0, 48, 1920, 1032) << QRect(1800, 12, 24, 24) << QPoint(1920 - margin - 400, 48 + margin);
        QTest::newRow("left, icon near bottom") << QRect(60, 0, 1860, 1080) << QRect(18, 1000, 24, 24) << QPoint(60 + margin, 1080 - margin - 560);
        QTest::newRow("right, icon in the middle") << QRect(0, 0, 1860, 1080) << QRect(1878, 528, 25, 25) << QPoint(1860 - margin - 400, 540 - 280);
        QTest::newRow("unknown icon goes to the bottom-right corner") << QRect(0, 0, 1920, 1032) << QRect() << QPoint(1920 - margin - 400, 1032 - margin - 560);
        QTest::newRow("second screen offset") << QRect(1920, 0, 1920, 1032) << QRect() << QPoint(1920 + 1920 - margin - 400, 1032 - margin - 560);
    }

    void popupPosition()
    {
        QFETCH(QRect, available);
        QFETCH(QRect, icon);
        QFETCH(QPoint, expected);

        const auto screenGeometry = available.left() >= screen.width() ? screen.translated(screen.width(), 0) : screen;
        QCOMPARE(TrayPopupGeometry::popupPosition(screenGeometry, available, icon, popupSize, margin), expected);
    }

    void popupLargerThanScreenStaysAtTopLeftMargin()
    {
        const auto available = QRect(0, 0, 300, 400);
        const auto position = TrayPopupGeometry::popupPosition(QRect(0, 0, 300, 440), available, QRect(280, 410, 16, 16), popupSize, margin);
        QCOMPARE(position, QPoint(margin, margin));
    }
};

QTEST_GUILESS_MAIN(TestModernTrayPopupGeometry)
#include "testmoderntraypopupgeometry.moc"
