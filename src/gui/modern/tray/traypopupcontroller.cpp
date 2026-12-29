/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "traypopupcontroller.h"

#include "account.h"
#include "accountmanager.h"
#include "accountstate.h"
#include "activity/activitylistmodel.h"
#include "activity/syncstatussummary.h"
#include "capabilities.h"
#include "folderman.h"
#include "modern/diagnostics/diagnostics.h"
#include "modern/theme/moderniconprovider.h"
#include "modern/tray/traypopupgeometry.h"
#include "openfilemanager.h"
#include "syncengine.h"
#include "systray.h"
#include "theme.h"
#include "tray/usermodel.h"

#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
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
constexpr auto transferRefreshInterval = std::chrono::seconds{1};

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
    , _transfers(new TransferListModel(this))
{
    connect(UserModel::instance(), &UserModel::currentUserChanged, this, &TrayPopupController::onCurrentUserChanged);
    connect(FolderMan::instance(), &FolderMan::folderSyncStateChange, this, &TrayPopupController::refreshSyncControl);
    connect(FolderMan::instance(), &FolderMan::folderListChanged, this, &TrayPopupController::refreshSyncControl);
    connect(AccountManager::instance(), &AccountManager::capabilitiesChanged, this, &TrayPopupController::brandingChanged);
    connect(this, &TrayPopupController::currentUserChanged, this, &TrayPopupController::brandingChanged);
    connect(_syncStatus, &SyncStatusSummary::syncIconChanged, this, &TrayPopupController::refreshSyncState);
    connect(_syncStatus, &SyncStatusSummary::syncingChanged, this, &TrayPopupController::refreshSyncState);
    _transferTimer.setInterval(transferRefreshInterval);
    connect(&_transferTimer, &QTimer::timeout, this, &TrayPopupController::refreshTransfers);
    onCurrentUserChanged();
    refreshSyncControl();
    refreshSyncState();
}

TrayPopupController::~TrayPopupController()
{
    // The popup window has no QObject parent and binds to this controller. It goes first, so it never
    // re-evaluates its bindings against a deleted controller or outlives the application at shutdown.
    delete _window.data();
}

User *TrayPopupController::currentUser() const
{
    return _currentUser;
}

SyncStatusSummary *TrayPopupController::syncStatus() const
{
    return _syncStatus;
}

TransferListModel *TrayPopupController::transfers() const
{
    return _transfers;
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

QString TrayPopupController::syncState() const
{
    return _syncState;
}

QString TrayPopupController::syncStateForIcon(const QUrl &syncIcon, const bool syncing)
{
    if (syncing) {
        return u"syncing"_s;
    }

    const auto theme = Theme::instance();
    if (syncIcon == theme->ok() || syncIcon == theme->syncStatusOk()) {
        return u"ok"_s;
    }
    if (syncIcon == theme->sync()) {
        return u"syncing"_s;
    }
    if (syncIcon == theme->pause()) {
        return u"paused"_s;
    }
    if (syncIcon == theme->warning()) {
        return u"warning"_s;
    }
    if (syncIcon == theme->offline() || syncIcon == theme->folderOffline()) {
        return u"offline"_s;
    }
    if (syncIcon == theme->error()) {
        return u"error"_s;
    }
    return u"ok"_s;
}

QString TrayPopupController::syncStateOf(const QUrl &syncIcon, const bool syncing) const
{
    return syncStateForIcon(syncIcon, syncing);
}

void TrayPopupController::revealInFileManager(const QString &localPath) const
{
    if (localPath.isEmpty() || !QFileInfo::exists(localPath)) {
        return;
    }
    showInFileManager(localPath);
}

void TrayPopupController::refreshSyncState()
{
    const auto state = syncStateForIcon(_syncStatus->syncIcon(), _syncStatus->syncing());
    if (state == _syncState) {
        return;
    }

    _syncState = state;
    Q_EMIT syncStateChanged();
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
    _transfers->clear();
    refreshTransfers();
    _transferTimer.start();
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

    // Activities are only fetched while an activity surface counts as open, which Systray records after show() returns.
    QTimer::singleShot(0, this, &TrayPopupController::refreshActivities);
    return true;
}

void TrayPopupController::refreshActivities()
{
    if (!isVisible()) {
        return;
    }

    UserModel::instance()->fetchCurrentActivityModel();
    UserModel::instance()->fetchActivityPreview(currentUserId());
}

void TrayPopupController::refreshTransfers()
{
    auto transfers = QList<TransferListModel::Transfer>{};
    const auto accountState = _currentUser ? _currentUser->accountState() : AccountStatePtr{};
    for (const auto folder : FolderMan::instance()->map()) {
        if (accountState && folder->accountState() == accountState.data() && folder->isSyncRunning()) {
            transfers.append(TransferListModel::transfersOf(folder->alias(), *folder->syncEngine().progressInfo()));
        }
    }
    _transfers->update(transfers, QDateTime::currentMSecsSinceEpoch());
}

QUrl TrayPopupController::serverLogo() const
{
    if (hasServerLogo()) {
        return currentAccount()->capabilities().serverLogo();
    }
    return QUrl(u"qrc:/client/theme/colored/wizard_logo.svg"_s);
}

bool TrayPopupController::hasServerLogo() const
{
    const auto account = currentAccount();
    if (!account) {
        return false;
    }
    const auto logo = account->capabilities().serverLogo();
    return logo.isValid() && !logo.isEmpty();
}

QColor TrayPopupController::brandColor() const
{
    if (const auto account = currentAccount()) {
        const auto color = account->capabilities().serverColor();
        if (color.isValid()) {
            return color;
        }
    }
    return Theme::instance()->wizardHeaderBackgroundColor();
}

AccountPtr TrayPopupController::currentAccount() const
{
    if (!_currentUser) {
        return {};
    }
    const auto accountState = _currentUser->accountState();
    return accountState ? accountState->account() : AccountPtr{};
}

QModelIndex TrayPopupController::activityModelIndex(const int activityIndex) const
{
    if (!_currentUser || activityIndex < 0) {
        return {};
    }
    const auto model = _currentUser->getActivityModel();
    if (!model || activityIndex >= model->rowCount()) {
        return {};
    }
    return model->index(activityIndex, 0);
}

QVariantMap TrayPopupController::itemTargets(const int activityIndex) const
{
    const auto index = activityModelIndex(activityIndex);
    if (!index.isValid()) {
        return {};
    }

    auto targets = QVariantMap{};
    const auto localPath = index.data(ActivityListModel::OpenablePathRole).toString();
    if (!localPath.isEmpty() && QFileInfo::exists(localPath)) {
        targets.insert(u"localPath"_s, localPath);
    }
    const auto webUrl = QUrl(index.data(ActivityListModel::LinkRole).toString());
    if (webUrl.isValid() && (webUrl.scheme() == "https"_L1 || webUrl.scheme() == "http"_L1)) {
        targets.insert(u"webUrl"_s, webUrl);
    }
    return targets;
}

void TrayPopupController::openItemLocally(const int activityIndex)
{
    const auto localPath = itemTargets(activityIndex).value(u"localPath"_s).toString();
    if (localPath.isEmpty()) {
        return;
    }
    hide();
    QDesktopServices::openUrl(QUrl::fromLocalFile(localPath));
}

void TrayPopupController::showItemInFolder(const int activityIndex)
{
    const auto localPath = itemTargets(activityIndex).value(u"localPath"_s).toString();
    if (localPath.isEmpty()) {
        return;
    }
    hide();
    revealInFileManager(localPath);
}

void TrayPopupController::openItemInBrowser(const int activityIndex)
{
    const auto webUrl = itemTargets(activityIndex).value(u"webUrl"_s).toUrl();
    if (!webUrl.isValid()) {
        return;
    }
    hide();
    QDesktopServices::openUrl(webUrl);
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

void TrayPopupController::prepareQmlEngine(QQmlEngine *engine)
{
    initModernTrayResources();
    if (engine && !engine->imageProvider(QLatin1String(ModernIconProvider::providerId))) {
        engine->addImageProvider(QLatin1String(ModernIconProvider::providerId), new ModernIconProvider);
    }
}

bool TrayPopupController::ensureWindow()
{
    if (_window) {
        return true;
    }

    const auto engine = Systray::instance()->trayEngine();
    if (!engine) {
        qCDebug(lcModernTrayPopup) << "Tray QML engine is not ready yet; skipping tray popup.";
        return false;
    }

    prepareQmlEngine(engine);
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
        if (_window && !_window->isVisible()) {
            _transferTimer.stop();
        }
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
    _transfers->clear();
    if (isVisible()) {
        refreshActivities();
        refreshTransfers();
    }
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
