/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#pragma once

#include "accountfwd.h"
#include "modern/tray/transferlistmodel.h"

#include <QColor>
#include <QElapsedTimer>
#include <QModelIndex>
#include <QObject>
#include <QPointer>
#include <QRect>
#include <QTimer>
#include <QUrl>
#include <QVariantMap>

class QQmlEngine;
class QQuickWindow;

namespace OCC
{
class SyncStatusSummary;
class User;
}

namespace OCC::Modern
{

/**
 * @brief Owns the modern tray popup window and the actions it offers.
 *
 * The popup is a frameless QML window placed next to the tray icon. It shows the
 * current account, its sync state, recent file changes and server notifications.
 * Everything else (settings, help, logs, quit) sits behind the cog menu.
 */
class TrayPopupController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(OCC::User *currentUser READ currentUser NOTIFY currentUserChanged)
    Q_PROPERTY(OCC::SyncStatusSummary *syncStatus READ syncStatus CONSTANT)
    Q_PROPERTY(OCC::Modern::TransferListModel *transfers READ transfers CONSTANT)
    Q_PROPERTY(bool canPauseSync READ canPauseSync NOTIFY syncControlChanged)
    Q_PROPERTY(bool canResumeSync READ canResumeSync NOTIFY syncControlChanged)
    Q_PROPERTY(QString appName READ appName CONSTANT)
    Q_PROPERTY(QString syncState READ syncState NOTIFY syncStateChanged)
    Q_PROPERTY(QUrl serverLogo READ serverLogo NOTIFY brandingChanged)
    Q_PROPERTY(QColor brandColor READ brandColor NOTIFY brandingChanged)
    Q_PROPERTY(bool hasServerLogo READ hasServerLogo NOTIFY brandingChanged)

public:
    static TrayPopupController *instance();

    [[nodiscard]] OCC::User *currentUser() const;
    [[nodiscard]] OCC::SyncStatusSummary *syncStatus() const;
    /// The current account's running uploads and downloads, kept up to date while the popup is visible.
    [[nodiscard]] OCC::Modern::TransferListModel *transfers() const;
    [[nodiscard]] bool canPauseSync() const;
    [[nodiscard]] bool canResumeSync() const;
    [[nodiscard]] QString appName() const;

    /// One of "ok", "syncing", "paused", "warning", "error" or "offline"; drives the popup's status colors.
    [[nodiscard]] QString syncState() const;
    /// Maps the icon chosen by SyncStatusSummary to a syncState() value.
    [[nodiscard]] static QString syncStateForIcon(const QUrl &syncIcon, bool syncing);

    /// The current server's theming logo, or the client's own logo when the server sends none.
    [[nodiscard]] QUrl serverLogo() const;
    /// True when serverLogo() comes from the server; the client's own logo is drawn without the brand background.
    [[nodiscard]] bool hasServerLogo() const;
    /// Background color the server logo is designed for.
    [[nodiscard]] QColor brandColor() const;

    /// What can be opened for a Recent or Notifications row: "localPath" (an existing local file or folder) and "webUrl".
    Q_INVOKABLE [[nodiscard]] QVariantMap itemTargets(int activityIndex) const;
    Q_INVOKABLE void openItemLocally(int activityIndex);
    Q_INVOKABLE void showItemInFolder(int activityIndex);
    Q_INVOKABLE void openItemInBrowser(int activityIndex);

    /// syncStateForIcon() for QML windows that have their own SyncStatusSummary.
    Q_INVOKABLE [[nodiscard]] QString syncStateOf(const QUrl &syncIcon, bool syncing) const;
    /// Opens the file manager with @p localPath selected; does nothing for a path that does not exist.
    Q_INVOKABLE void revealInFileManager(const QString &localPath) const;

    /// Loads the modern QML resources and icon provider into @p engine; safe to call more than once.
    static void prepareQmlEngine(QQmlEngine *engine);

    /// Shows the popup next to @p iconGeometry. Returns false if the window could not be created.
    bool show(const QRect &iconGeometry);
    void hide();
    [[nodiscard]] bool isVisible() const;

    Q_INVOKABLE void openLocalFolder();
    Q_INVOKABLE void openInBrowser();
    Q_INVOKABLE void openSettings();
    Q_INVOKABLE void openHelp();
    Q_INVOKABLE void openLogFolder();
    Q_INVOKABLE void openActivities();
    Q_INVOKABLE void reconnect();
    Q_INVOKABLE void quit();
    Q_INVOKABLE void setSyncPaused(bool paused);
    Q_INVOKABLE void openNotification(bool opensSettings);
    Q_INVOKABLE void triggerNotificationAction(int activityIndex, int actionIndex, const QString &actionType);
    Q_INVOKABLE void dismissNotification(int activityIndex);

Q_SIGNALS:
    void currentUserChanged();
    void syncControlChanged();
    void syncStateChanged();
    void brandingChanged();
    /// Asks the QML side to show the first tab again and scroll lists to the top.
    void aboutToShow();

private:
    explicit TrayPopupController(QObject *parent = nullptr);
    ~TrayPopupController() override;

    bool ensureWindow();
    void onCurrentUserChanged();
    void onWindowActiveChanged();
    void refreshSyncControl();
    void refreshSyncState();
    void refreshActivities();
    void refreshTransfers();
    [[nodiscard]] QModelIndex activityModelIndex(int activityIndex) const;
    [[nodiscard]] OCC::AccountPtr currentAccount() const;
    [[nodiscard]] int currentUserId() const;

    QPointer<QQuickWindow> _window;
    OCC::SyncStatusSummary *_syncStatus = nullptr;
    TransferListModel *_transfers = nullptr;
    QTimer _transferTimer;
    QPointer<OCC::User> _currentUser;
    QElapsedTimer _hiddenByFocusLoss;
    bool _hidingExplicitly = false;
    bool _canPauseSync = false;
    bool _canResumeSync = false;
    QString _syncState;
};

}
