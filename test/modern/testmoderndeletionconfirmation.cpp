/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "modern/sync/deletionconfirmation.h"

#include <QMessageBox>
#include <QTest>

using OCC::Modern::DeletionConfirmation;
using namespace Qt::StringLiterals;

class TestModernDeletionConfirmation : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void detailsListEveryPath()
    {
        QCOMPARE(DeletionConfirmation::detailsText({u"A/a1"_s, u"B"_s}), u"A/a1\nB"_s);
        QCOMPARE(DeletionConfirmation::detailsText({}), QString());
    }

    void detailsAreCutAfterTheLimit()
    {
        auto paths = QStringList{};
        for (auto i = 0; i < DeletionConfirmation::maxListedItems + 3; ++i) {
            paths.append(u"file%1"_s.arg(i));
        }
        const auto lines = DeletionConfirmation::detailsText(paths).split(u'\n');
        QCOMPARE(lines.size(), DeletionConfirmation::maxListedItems + 1);
        QCOMPARE(lines.first(), u"file0"_s);
        QCOMPARE(lines.at(DeletionConfirmation::maxListedItems - 1), u"file%1"_s.arg(DeletionConfirmation::maxListedItems - 1));
        QVERIFY(lines.last().contains(u'3'));
    }

    void describeSaysWhereItemsGo()
    {
        QMessageBox down;
        DeletionConfirmation::describe(&down, OCC::SyncFileItem::Down, {u"A/a1"_s});
        QVERIFY(down.informativeText().contains(u"Recycle Bin"_s));
        QCOMPARE(down.detailedText(), u"A/a1"_s);

        QMessageBox up;
        DeletionConfirmation::describe(&up, OCC::SyncFileItem::Up, {u"A/a1"_s, u"A/a2"_s});
        QVERIFY(!up.informativeText().contains(u"Recycle Bin"_s));
        QVERIFY(up.informativeText().contains(u'2'));
    }
};

QTEST_MAIN(TestModernDeletionConfirmation)
#include "testmoderndeletionconfirmation.moc"
