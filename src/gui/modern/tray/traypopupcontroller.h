/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#pragma once

#include <QElapsedTimer>
#include <QObject>
#include <QPointer>
#include <QRect>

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
    Q_PROPERTY(bool canPauseSync READ canPauseSync NOTIFY syncControlChanged)
    Q_PROPERTY(bool canResumeSync READ canResumeSync NOTIFY syncControlChanged)
    Q_PROPERTY(QString appName READ appName CONSTANT)
    Q_PROPERTY(QString syncState READ syncState NOTIFY syncStateChanged)

public:
    static TrayPopupController *instance();

    [[nodiscard]] OCC::User *currentUser() const;
    [[nodiscard]] OCC::SyncStatusSummary *syncStatus() const;
    [[nodiscard]] bool canPauseSync() const;
    [[nodiscard]] bool canResumeSync() const;
    [[nodiscard]] QString appName() const;

    /// One of "ok", "syncing", "paused", "warning", "error" or "offline"; drives the popup's status colors.
    [[nodiscard]] QString syncState() const;
    /// Maps the icon chosen by SyncStatusSummary to a syncState() value.
    [[nodiscard]] static QString syncStateForIcon(const QUrl &syncIcon, bool syncing);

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
    /// Asks the QML side to show the first tab again and scroll lists to the top.
    void aboutToShow();

private:
    explicit TrayPopupController(QObject *parent = nullptr);

    bool ensureWindow();
    void onCurrentUserChanged();
    void onWindowActiveChanged();
    void refreshSyncControl();
    void refreshSyncState();
    [[nodiscard]] int currentUserId() const;

    QPointer<QQuickWindow> _window;
    OCC::SyncStatusSummary *_syncStatus = nullptr;
    QPointer<OCC::User> _currentUser;
    QElapsedTimer _hiddenByFocusLoss;
    bool _hidingExplicitly = false;
    bool _canPauseSync = false;
    bool _canResumeSync = false;
    QString _syncState;
};

}
