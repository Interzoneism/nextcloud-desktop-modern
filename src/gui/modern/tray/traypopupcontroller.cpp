/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "traypopupcontroller.h"

#include "activity/syncstatussummary.h"
#include "folderman.h"
#include "modern/diagnostics/diagnostics.h"
#include "modern/tray/traypopupgeometry.h"
#include "systray.h"
#include "theme.h"
#include "tray/usermodel.h"

#include <QDesktopServices>
#include <QDir>
#include <QGuiApplication>
#include <QLoggingCategory>
#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QQuickWindow>
#include <QScreen>
#include <QTimer>
#include <QUrl>

using namespace Qt::StringLiterals;

static void initModernTrayResources()
{
    Q_INIT_RESOURCE(modern);
}

namespace OCC::Modern
{

Q_LOGGING_CATEGORY(lcModernTrayPopup, "nextcloud.modern.tray", QtInfoMsg)

namespace
{
constexpr auto popupMargin = 8;

// A click on the tray icon first deactivates the open popup and then asks to show it again.
// Requests within this interval after a focus-loss hide are treated as that same click.
constexpr auto reopenAfterFocusLossGuardMs = 300;

const auto trayPopupQmlUrl = u"qrc:/qml/src/gui/modern/qml/TrayPopup.qml"_s;
}

TrayPopupController *TrayPopupController::instance()
{
    static auto *const controller = new TrayPopupController(qApp);
    return controller;
}

TrayPopupController::TrayPopupController(QObject *parent)
    : QObject(parent)
    , _syncStatus(new SyncStatusSummary(this))
{
    connect(UserModel::instance(), &UserModel::currentUserChanged, this, &TrayPopupController::onCurrentUserChanged);
    connect(FolderMan::instance(), &FolderMan::folderSyncStateChange, this, &TrayPopupController::refreshSyncControl);
    connect(FolderMan::instance(), &FolderMan::folderListChanged, this, &TrayPopupController::refreshSyncControl);
    onCurrentUserChanged();
    refreshSyncControl();
}

User *TrayPopupController::currentUser() const
{
    return _currentUser;
}

SyncStatusSummary *TrayPopupController::syncStatus() const
{
    return _syncStatus;
}

bool TrayPopupController::canPauseSync() const
{
    return _canPauseSync;
}

bool TrayPopupController::canResumeSync() const
{
    return _canResumeSync;
}

QString TrayPopupController::appName() const
{
    return Theme::instance()->appNameGUI();
}

bool TrayPopupController::show(const QRect &iconGeometry)
{
    if (_hiddenByFocusLoss.isValid() && !_hiddenByFocusLoss.hasExpired(reopenAfterFocusLossGuardMs)) {
        _hiddenByFocusLoss.invalidate();
        return false;
    }

    if (!ensureWindow()) {
        return false;
    }

    refreshSyncControl();
    UserModel::instance()->fetchCurrentActivityModel();
    Q_EMIT aboutToShow();

    auto screen = iconGeometry.isValid() ? QGuiApplication::screenAt(iconGeometry.center()) : nullptr;
    if (!screen) {
        screen = QGuiApplication::primaryScreen();
    }
    if (screen) {
        _window->setScreen(screen);
        const auto position = TrayPopupGeometry::popupPosition(screen->geometry(), screen->availableGeometry(), iconGeometry, _window->size(), popupMargin);
        _window->setPosition(position);
    }

    _window->show();
    _window->raise();
    _window->requestActivate();
    return true;
}

void TrayPopupController::hide()
{
    if (!_window) {
        return;
    }

    _hidingExplicitly = true;
    _window->hide();
    _hidingExplicitly = false;
}

bool TrayPopupController::isVisible() const
{
    return _window && _window->isVisible();
}

bool TrayPopupController::ensureWindow()
{
    if (_window) {
        return true;
    }

    const auto systray = Systray::instance();
    systray->createTrayEngine();
    const auto engine = systray->trayEngine();
    if (!engine) {
        qCWarning(lcModernTrayPopup) << "No QML engine for the tray popup.";
        return false;
    }

    initModernTrayResources();
    QQmlComponent component(engine, QUrl(trayPopupQmlUrl));
    if (component.isError()) {
        qCWarning(lcModernTrayPopup) << "Could not load the tray popup:" << component.errorString();
        return false;
    }

    const QVariantMap initialProperties{{u"controller"_s, QVariant::fromValue(this)}};
    const auto createdObject = component.createWithInitialProperties(initialProperties);
    _window = qobject_cast<QQuickWindow *>(createdObject);
    if (!_window) {
        qCWarning(lcModernTrayPopup) << "The tray popup component did not create a window.";
        delete createdObject;
        return false;
    }

    connect(_window, &QWindow::activeChanged, this, &TrayPopupController::onWindowActiveChanged);
    connect(_window, &QWindow::visibleChanged, this, [this] {
        if (_window && !_window->isVisible() && Systray::instance()->isOpen()) {
            Systray::instance()->setIsOpen(false);
        }
    });
    return true;
}

void TrayPopupController::onWindowActiveChanged()
{
    if (!_window || _hidingExplicitly || _window->isActive() || !_window->isVisible()) {
        return;
    }

    hide();
    _hiddenByFocusLoss.start();
}

void TrayPopupController::onCurrentUserChanged()
{
    const auto user = UserModel::instance()->currentUser();
    if (_currentUser == user) {
        return;
    }

    _currentUser = user;
    _syncStatus->loadForAccount(user ? user->accountState() : AccountStatePtr{});
    Q_EMIT currentUserChanged();
}

void TrayPopupController::refreshSyncControl()
{
    const auto state = Systray::instance()->syncControlState();
    const auto canPause = state == Systray::SyncControlState::Pause || state == Systray::SyncControlState::PauseAndResume;
    const auto canResume = state == Systray::SyncControlState::Resume || state == Systray::SyncControlState::PauseAndResume;
    if (canPause == _canPauseSync && canResume == _canResumeSync) {
        return;
    }

    _canPauseSync = canPause;
    _canResumeSync = canResume;
    Q_EMIT syncControlChanged();
}

int TrayPopupController::currentUserId() const
{
    return UserModel::instance()->currentUserId();
}

void TrayPopupController::openLocalFolder()
{
    hide();
    const auto user = currentUser();
    if (!user) {
        return;
    }

    if (user->hasLocalFolder()) {
        UserModel::instance()->openCurrentAccountLocalFolder();
    }
#ifdef BUILD_FILE_PROVIDER_MODULE
    else if (user->hasFileProvider()) {
        UserModel::instance()->openCurrentAccountFileProviderDomain();
    }
#endif
}

void TrayPopupController::openInBrowser()
{
    hide();
    UserModel::instance()->openCurrentAccountServer();
}

void TrayPopupController::openSettings()
{
    hide();
    QTimer::singleShot(0, Systray::instance(), [] {
        Q_EMIT Systray::instance()->openSettings();
    });
}

void TrayPopupController::openHelp()
{
    hide();
    QTimer::singleShot(0, Systray::instance(), [] {
        Q_EMIT Systray::instance()->openHelp();
    });
}

void TrayPopupController::openLogFolder()
{
    hide();
    const auto logDirectory = Diagnostics::logDirectory();
    QDir().mkpath(logDirectory);
    QDesktopServices::openUrl(QUrl::fromLocalFile(logDirectory));
}

void TrayPopupController::openActivities()
{
    hide();
    Systray::instance()->showActivitiesWindow(currentUserId());
}

void TrayPopupController::reconnect()
{
    hide();
    UserModel::instance()->login(currentUserId());
}

void TrayPopupController::quit()
{
    hide();
    QTimer::singleShot(0, Systray::instance(), [] {
        Q_EMIT Systray::instance()->shutdown();
    });
}

void TrayPopupController::setSyncPaused(const bool paused)
{
    Systray::instance()->setSyncIsPaused(paused);
    refreshSyncControl();
}

void TrayPopupController::openNotification(const bool opensSettings)
{
    if (opensSettings) {
        openSettings();
        return;
    }
    openActivities();
}

void TrayPopupController::triggerNotificationAction(const int activityIndex, const int actionIndex, const QString &actionType)
{
    if (actionType == "dismiss"_L1) {
        dismissNotification(activityIndex);
        return;
    }
    if (actionType == "openActivities"_L1) {
        openActivities();
        return;
    }

    hide();
    UserModel::instance()->triggerNotificationAction(currentUserId(), activityIndex, actionIndex);
}

void TrayPopupController::dismissNotification(const int activityIndex)
{
    UserModel::instance()->dismissNotification(currentUserId(), activityIndex);
}

}
