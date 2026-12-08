/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "foldermantestutils.h"
#include "modern/tray/traypopupcontroller.h"
#include "systray.h"
#include "theme.h"
#include "tray/usermodel.h"

#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QStandardItemModel>
#include <QStandardPaths>
#include <QTest>

using namespace Qt::StringLiterals;
using OCC::Modern::TrayPopupController;

namespace
{
// Stand-in for ActivityListModel with the roles the Activity window reads.
class FakeActivityModel : public QStandardItemModel
{
public:
    enum Role {
        SubjectRole = Qt::UserRole + 1,
        MessageRole,
        DisplayPathRole,
        ObjectNameRole,
        ObjectTypeRole,
        TypeRole,
        IconRole,
        DateTimeRole,
        ActionButtonsRole,
        DismissableRole,
        OpenablePathRole,
        LinkRole,
    };

    using QStandardItemModel::QStandardItemModel;

    [[nodiscard]] QHash<int, QByteArray> roleNames() const override
    {
        return {
            {SubjectRole, "subject"},
            {MessageRole, "message"},
            {DisplayPathRole, "displayPath"},
            {ObjectNameRole, "objectName"},
            {ObjectTypeRole, "objectType"},
            {TypeRole, "type"},
            {IconRole, "icon"},
            {DateTimeRole, "dateTime"},
            {ActionButtonsRole, "linksForActionButtons"},
            {DismissableRole, "isDismissable"},
            {OpenablePathRole, "openablePath"},
            {LinkRole, "link"},
        };
    }

    void addRow(const QString &subject, const QString &path, const QString &objectType, const QString &type, const QString &icon)
    {
        auto item = new QStandardItem;
        item->setData(subject, SubjectRole);
        item->setData(QString(), MessageRole);
        item->setData(path, DisplayPathRole);
        item->setData(path, ObjectNameRole);
        item->setData(objectType, ObjectTypeRole);
        item->setData(type, TypeRole);
        item->setData(icon, IconRole);
        item->setData(u"1 hour ago"_s, DateTimeRole);
        item->setData(QVariantList{}, ActionButtonsRole);
        item->setData(false, DismissableRole);
        item->setData(QString(), OpenablePathRole);
        item->setData(QString(), LinkRole);
        appendRow(item);
    }
};
}

class TestModernTrayPopup : public QObject
{
    Q_OBJECT

    std::unique_ptr<FolderManTestHelper> _folderManHelper;

    static QQuickWindow *popupWindow()
    {
        const auto windows = QGuiApplication::topLevelWindows();
        for (const auto window : windows) {
            if (window->objectName() == "modernTrayPopup"_L1) {
                return qobject_cast<QQuickWindow *>(window);
            }
        }
        return nullptr;
    }

    static QVariantMap previewItem(const QString &title, const QString &subtitle, const int activityIndex)
    {
        return {
            {u"title"_s, title},
            {u"subtitle"_s, subtitle},
            {u"dateTime"_s, u"2 min ago"_s},
            {u"activityIndex"_s, activityIndex},
            {u"canDismiss"_s, true},
            {u"actions"_s, QVariantList{QVariantMap{{u"label"_s, u"Accept"_s}, {u"actionType"_s, u"web"_s}, {u"actionIndex"_s, 0}}}},
        };
    }

    static void ensureTrayEngineReady()
    {
        if (OCC::Systray::instance()->trayEngine()) {
            return;
        }
        qmlRegisterSingletonInstance("com.nextcloud.desktopclient", 1, 0, "UserModel", OCC::UserModel::instance());
        qmlRegisterSingletonInstance("com.nextcloud.desktopclient", 1, 0, "Theme", OCC::Theme::instance());
        OCC::Systray::instance()->createTrayEngine();
    }

private Q_SLOTS:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);

        Q_INIT_RESOURCE(resources);
        Q_INIT_RESOURCE(theme);

        _folderManHelper = std::make_unique<FolderManTestHelper>();
    }

    void skipsShowBeforeTrayEngineIsReady()
    {
        const auto controller = TrayPopupController::instance();
        QCOMPARE(OCC::Systray::instance()->trayEngine(), nullptr);

        QVERIFY(!controller->show(QRect()));
        QVERIFY(!controller->isVisible());
        QCOMPARE(OCC::Systray::instance()->trayEngine(), nullptr);

        ensureTrayEngineReady();
        QVERIFY(controller->show(QRect()));
        QVERIFY(controller->isVisible());
        controller->hide();
        QVERIFY(!controller->isVisible());
    }

    void showsPopupWithoutAccountAndHidesIt()
    {
        ensureTrayEngineReady();
        const auto controller = TrayPopupController::instance();
        QSignalSpy aboutToShowSpy(controller, &TrayPopupController::aboutToShow);

        QVERIFY(controller->show(QRect()));
        QCOMPARE(aboutToShowSpy.count(), 1);
        QVERIFY(controller->isVisible());

        const auto window = popupWindow();
        QVERIFY(window);
        QVERIFY(window->flags().testFlag(Qt::FramelessWindowHint));
        QVERIFY(window->flags().testFlag(Qt::Tool));

        const auto tabBar = window->findChild<QQuickItem *>(u"modernPopupTabBar"_s);
        QVERIFY(tabBar);
        QCOMPARE(tabBar->property("currentIndex").toInt(), 0);
        QCOMPARE(tabBar->property("count").toInt(), 2);

        const auto recentList = window->findChild<QQuickItem *>(u"modernPopupRecentList"_s);
        QVERIFY(recentList);
        QCOMPARE(recentList->property("count").toInt(), 0);

        const auto viewAll = window->findChild<QQuickItem *>(u"modernPopupViewAllButton"_s);
        QVERIFY(viewAll);
        QVERIFY(!viewAll->isEnabled());

        controller->hide();
        QVERIFY(!controller->isVisible());
    }

    void reopeningResetsToFirstTab()
    {
        ensureTrayEngineReady();
        const auto controller = TrayPopupController::instance();
        QVERIFY(controller->show(QRect()));
        const auto window = popupWindow();
        QVERIFY(window);

        const auto tabBar = window->findChild<QQuickItem *>(u"modernPopupTabBar"_s);
        QVERIFY(tabBar);
        tabBar->setProperty("currentIndex", 1);
        controller->hide();

        QVERIFY(controller->show(QRect()));
        QCOMPARE(tabBar->property("currentIndex").toInt(), 0);
        controller->hide();
    }

    void syncControlIsUnavailableWithoutFolders()
    {
        ensureTrayEngineReady();
        const auto controller = TrayPopupController::instance();
        QVERIFY(!controller->canPauseSync());
        QVERIFY(!controller->canResumeSync());
    }

    void previewListShowsItemsAndForwardsActions()
    {
        ensureTrayEngineReady();
        QQmlComponent component(OCC::Systray::instance()->trayEngine(), QUrl(u"qrc:/qml/src/gui/modern/qml/ActivityPreviewList.qml"_s));
        QVERIFY2(!component.isError(), qPrintable(component.errorString()));

        const auto model = QVariantList{previewItem(u"Talk"_s, u"Hello"_s, 4), previewItem(u"Update available"_s, QString(), 7)};
        const auto list = std::unique_ptr<QObject>(component.createWithInitialProperties({
            {u"emptyIconName"_s, u"alert"_s},
            {u"emptyText"_s, u"No notifications"_s},
            {u"model"_s, model},
            {u"width"_s, 400},
            {u"height"_s, 400},
        }));
        QVERIFY2(list, qPrintable(component.errorString()));
        QCOMPARE(list->property("count").toInt(), 2);

        QQuickItem *firstRow = nullptr;
        QVERIFY(QMetaObject::invokeMethod(list.get(), "itemAtIndex", Q_RETURN_ARG(QQuickItem *, firstRow), Q_ARG(int, 0)));
        QVERIFY(firstRow);

        const auto actionRepeater = firstRow->findChild<QQuickItem *>(u"modernPreviewActionRepeater"_s);
        QVERIFY(actionRepeater);
        QCOMPARE(actionRepeater->property("count").toInt(), 1);

        const auto dismissButton = firstRow->findChild<QQuickItem *>(u"modernPreviewDismissButton"_s);
        QVERIFY(dismissButton);
        QVERIFY(dismissButton->isVisible());

        QSignalSpy actionSpy(list.get(), SIGNAL(actionTriggered(int, int, QString)));
        QSignalSpy dismissSpy(list.get(), SIGNAL(dismissRequested(int)));

        QVERIFY(QMetaObject::invokeMethod(firstRow, "actionTriggered", Q_ARG(int, 4), Q_ARG(int, 0), Q_ARG(QString, u"web"_s)));
        QCOMPARE(actionSpy.count(), 1);
        QCOMPARE(actionSpy.first().at(0).toInt(), 4);
        QCOMPARE(actionSpy.first().at(2).toString(), u"web"_s);

        QVERIFY(QMetaObject::invokeMethod(dismissButton, "clicked"));
        QCOMPARE(dismissSpy.count(), 1);
        QCOMPARE(dismissSpy.first().at(0).toInt(), 4);
    }

    void previewListIsEmptyWithoutItems()
    {
        ensureTrayEngineReady();
        QQmlComponent component(OCC::Systray::instance()->trayEngine(), QUrl(u"qrc:/qml/src/gui/modern/qml/ActivityPreviewList.qml"_s));
        const auto list = std::unique_ptr<QObject>(component.createWithInitialProperties({
            {u"emptyIconName"_s, u"history"_s},
            {u"emptyText"_s, u"No recent file changes"_s},
            {u"model"_s, QVariantList{}},
        }));
        QVERIFY2(list, qPrintable(component.errorString()));
        QCOMPARE(list->property("count").toInt(), 0);
    }
    void syncStateFollowsTheSyncIcon_data()
    {
        QTest::addColumn<QUrl>("icon");
        QTest::addColumn<bool>("syncing");
        QTest::addColumn<QString>("expected");

        const auto theme = OCC::Theme::instance();
        QTest::newRow("ok") << theme->ok() << false << u"ok"_s;
        QTest::newRow("status ok") << theme->syncStatusOk() << false << u"ok"_s;
        QTest::newRow("sync icon") << theme->sync() << false << u"syncing"_s;
        QTest::newRow("syncing wins over icon") << theme->ok() << true << u"syncing"_s;
        QTest::newRow("paused") << theme->pause() << false << u"paused"_s;
        QTest::newRow("warning") << theme->warning() << false << u"warning"_s;
        QTest::newRow("error") << theme->error() << false << u"error"_s;
        QTest::newRow("offline") << theme->offline() << false << u"offline"_s;
        QTest::newRow("folder offline") << theme->folderOffline() << false << u"offline"_s;
        QTest::newRow("unknown icon") << QUrl(u"qrc:/unknown.svg"_s) << false << u"ok"_s;
    }

    void syncStateFollowsTheSyncIcon()
    {
        QFETCH(QUrl, icon);
        QFETCH(bool, syncing);
        QFETCH(QString, expected);
        QCOMPARE(TrayPopupController::syncStateForIcon(icon, syncing), expected);
    }

    void fileTilePicksKindAndBadge_data()
    {
        QTest::addColumn<QString>("fileName");
        QTest::addColumn<QString>("systemIconName");
        QTest::addColumn<QString>("expectedIcon");
        QTest::addColumn<bool>("hasBadge");

        QTest::newRow("video") << u"Sofia full pre.mov"_s << u"doc"_s << u"file-video"_s << false;
        QTest::newRow("deleted archive") << u"hero_lines.zip"_s << u"trash"_s << u"file-archive"_s << true;
        QTest::newRow("upper case extension") << u"IMG_4821.HEIC"_s << u"doc"_s << u"file-image"_s << false;
        QTest::newRow("renamed folder") << u"Holiday photos"_s << u"pencil"_s << u"file-folder"_s << true;
        QTest::newRow("unknown extension") << u"notes.xyz"_s << u"doc"_s << u"file-document"_s << false;
        QTest::newRow("sync problem") << u"report.docx"_s << u"exclamationmark.triangle"_s << u"file-text"_s << true;
        QTest::newRow("chat") << u"Erik"_s << u"message"_s << u"chat"_s << false;
        QTest::newRow("empty") << QString() << QString() << u"file-document"_s << false;
    }

    void fileTilePicksKindAndBadge()
    {
        QFETCH(QString, fileName);
        QFETCH(QString, systemIconName);
        QFETCH(QString, expectedIcon);
        QFETCH(bool, hasBadge);

        ensureTrayEngineReady();
        QQmlComponent component(OCC::Systray::instance()->trayEngine(), QUrl(u"qrc:/qml/src/gui/modern/qml/FileTile.qml"_s));
        QVERIFY2(!component.isError(), qPrintable(component.errorString()));
        const auto tile = std::unique_ptr<QObject>(component.createWithInitialProperties({
            {u"fileName"_s, fileName},
            {u"systemIconName"_s, systemIconName},
        }));
        QVERIFY2(tile, qPrintable(component.errorString()));

        const auto kind = tile->property("kind").toMap();
        QCOMPARE(kind.value(u"icon"_s).toString(), expectedIcon);
        QCOMPARE(!tile->property("badge").isNull() && tile->property("badge").toMap().contains(u"icon"_s), hasBadge);
    }
    void brandingFallsBackWithoutAccount()
    {
        ensureTrayEngineReady();
        const auto controller = TrayPopupController::instance();
        QVERIFY(!controller->currentUser());
        QVERIFY(!controller->hasServerLogo());
        QCOMPARE(controller->serverLogo(), QUrl(u"qrc:/client/theme/colored/wizard_logo.svg"_s));
        QCOMPARE(controller->brandColor(), OCC::Theme::instance()->wizardHeaderBackgroundColor());
    }

    void itemTargetsAreEmptyForUnknownRows()
    {
        const auto controller = TrayPopupController::instance();
        QVERIFY(controller->itemTargets(-1).isEmpty());
        QVERIFY(controller->itemTargets(0).isEmpty());
        QVERIFY(controller->itemTargets(1000).isEmpty());
        // Nothing to open: these must not crash or open anything.
        controller->openItemLocally(0);
        controller->showItemInFolder(0);
        controller->openItemInBrowser(0);
    }

    void contextMenuOffersOnlyAvailableTargets_data()
    {
        QTest::addColumn<QVariantMap>("targets");
        QTest::addColumn<bool>("canDismiss");
        QTest::addColumn<bool>("hasEntries");
        QTest::addColumn<bool>("openVisible");
        QTest::addColumn<bool>("browserVisible");

        QTest::newRow("local and web") << QVariantMap{{u"localPath"_s, u"/tmp/a.txt"_s}, {u"webUrl"_s, QUrl(u"https://cloud.example.com/f/1"_s)}} << false
                                       << true << true << true;
        QTest::newRow("web only") << QVariantMap{{u"webUrl"_s, QUrl(u"https://cloud.example.com/f/1"_s)}} << false << true << false << true;
        QTest::newRow("dismiss only") << QVariantMap{} << true << true << false << false;
        QTest::newRow("nothing") << QVariantMap{} << false << false << false << false;
    }

    void contextMenuOffersOnlyAvailableTargets()
    {
        QFETCH(QVariantMap, targets);
        QFETCH(bool, canDismiss);
        QFETCH(bool, hasEntries);
        QFETCH(bool, openVisible);
        QFETCH(bool, browserVisible);

        ensureTrayEngineReady();
        QQmlComponent component(OCC::Systray::instance()->trayEngine(), QUrl(u"qrc:/qml/src/gui/modern/qml/ItemContextMenu.qml"_s));
        QVERIFY2(!component.isError(), qPrintable(component.errorString()));
        const auto menu = std::unique_ptr<QObject>(component.createWithInitialProperties({
            {u"activityIndex"_s, 3},
            {u"targets"_s, targets},
            {u"canDismiss"_s, canDismiss},
        }));
        QVERIFY2(menu, qPrintable(component.errorString()));
        QCOMPARE(menu->property("hasEntries").toBool(), hasEntries);

        const auto openItem = menu->findChild<QObject *>(u"modernContextMenuOpen"_s);
        const auto browserItem = menu->findChild<QObject *>(u"modernContextMenuOpenInBrowser"_s);
        QVERIFY(openItem);
        QVERIFY(browserItem);
        // The entries' own visibility also depends on the menu being open, so check the flags they bind to.
        QCOMPARE(menu->property("hasLocalFile").toBool(), openVisible);
        QCOMPARE(menu->property("hasWebUrl").toBool(), browserVisible);

        QSignalSpy browserSpy(menu.get(), SIGNAL(openInBrowserRequested(int)));
        QVERIFY(QMetaObject::invokeMethod(browserItem, "triggered"));
        QCOMPARE(browserSpy.count(), 1);
        QCOMPARE(browserSpy.first().at(0).toInt(), 3);
    }
    void activitiesWindowFiltersRows_data()
    {
        QTest::addColumn<QString>("filter");
        QTest::addColumn<QList<bool>>("visibleRows");

        QTest::newRow("all") << u"all"_s << QList<bool>{true, true, true, true};
        QTest::newRow("files") << u"files"_s << QList<bool>{true, false, true, false};
        QTest::newRow("notifications") << u"notifications"_s << QList<bool>{false, true, false, false};
        QTest::newRow("problems") << u"problems"_s << QList<bool>{false, false, true, true};
    }

    void activitiesWindowFiltersRows()
    {
        QFETCH(QString, filter);
        QFETCH(QList<bool>, visibleRows);

        ensureTrayEngineReady();
        TrayPopupController::prepareQmlEngine(OCC::Systray::instance()->trayEngine());

        struct Row {
            QString subject, path, objectType, type, icon;
        };
        const auto rows = QList<Row>{
            {u"You changed notes.txt"_s, u"/notes.txt"_s, u"files"_s, u"Activity"_s, u"image://svgimage-custom-color/change.svg"_s},
            {u"Anna shared a folder"_s, QString(), u"remote_share"_s, u"Notification"_s, u"image://svgimage-custom-color/info.svg"_s},
            {u"Could not upload clip.mov"_s, u"/clip.mov"_s, u"files"_s, u"File"_s, u"image://svgimage-custom-color/error.svg"_s},
            {u"Server unreachable"_s, QString(), QString(), u"Sync"_s, u"image://svgimage-custom-color/error.svg"_s},
        };
        FakeActivityModel model;
        for (const auto &row : rows) {
            model.addRow(row.subject, row.path, row.objectType, row.type, row.icon);
        }

        QQmlComponent component(OCC::Systray::instance()->trayEngine(), QUrl(u"qrc:/qml/src/gui/modern/qml/ActivitiesWindow.qml"_s));
        QVERIFY2(!component.isError(), qPrintable(component.errorString()));
        const auto window = std::unique_ptr<QObject>(component.createWithInitialProperties({
            {u"controller"_s, QVariant::fromValue(TrayPopupController::instance())},
            {u"activityModel"_s, QVariant::fromValue(static_cast<QObject *>(&model))},
            {u"account"_s, QVariantMap{{u"name"_s, u"Alice"_s}, {u"server"_s, u"cloud.example.com"_s}}},
        }));
        QVERIFY2(window, qPrintable(component.errorString()));
        window->setProperty("filter", filter);

        const auto list = window->findChild<QQuickItem *>(u"modernActivityList"_s);
        QVERIFY(list);
        QTRY_COMPARE(list->property("count").toInt(), rows.size());

        // Delegates are only created for a shown window, so the row filter the delegates bind to is checked directly.
        for (auto index = 0; index < rows.size(); ++index) {
            const auto &row = rows.at(index);
            auto passes = QVariant{};
            QVERIFY(QMetaObject::invokeMethod(window.get(),
                                              "passesFilter",
                                              Q_RETURN_ARG(QVariant, passes),
                                              Q_ARG(QVariant, row.type),
                                              Q_ARG(QVariant, row.objectType),
                                              Q_ARG(QVariant, row.icon)));
            QVERIFY2(passes.toBool() == visibleRows.at(index), qPrintable(row.subject));
        }
    }
};

QTEST_MAIN(TestModernTrayPopup)
#include "testmoderntraypopup.moc"
