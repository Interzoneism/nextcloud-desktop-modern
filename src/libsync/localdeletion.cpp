/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "localdeletion.h"

#include "filesystem.h"

#include <QDate>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QLoggingCategory>
#include <QMutex>
#include <QScopeGuard>
#include <QSet>
#include <QStandardPaths>

#include <algorithm>
#include <atomic>
#include <system_error>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#include <shlobj.h>
#include <shobjidl.h>
#endif

using namespace Qt::StringLiterals;

namespace OCC::LocalDeletion
{

Q_LOGGING_CATEGORY(lcLocalDeletion, "nextcloud.sync.safety.localdeletion", QtInfoMsg)

namespace
{

std::atomic_bool s_recycleBinEnabled = true;
QMutex s_backupDirectoryMutex;
QString s_backupDirectory;

QString joinRelative(const QString &folder, const QString &name)
{
    return folder.isEmpty() ? name : QString(folder + u'/' + name);
}

#ifdef Q_OS_WIN
/**
 * Cancels a delete that the shell would carry out without the Recycle Bin, for example for an
 * item that is larger than the bin, and remembers where a recycled item went.
 */
class RecycleOnlySink : public IFileOperationProgressSink
{
public:
    HRESULT deleteResult = E_FAIL;
    bool wouldDestroy = false;
    QString location;

    ULONG STDMETHODCALLTYPE AddRef() override
    {
        return ++_ref;
    }
    ULONG STDMETHODCALLTYPE Release() override
    {
        const auto ref = --_ref;
        if (ref == 0) {
            delete this;
        }
        return ref;
    }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void **object) override
    {
        if (!object) {
            return E_POINTER;
        }
        *object = nullptr;
        if (iid == __uuidof(IUnknown)) {
            *object = static_cast<IUnknown *>(this);
        } else if (iid == __uuidof(IFileOperationProgressSink)) {
            *object = static_cast<IFileOperationProgressSink *>(this);
        } else {
            return E_NOINTERFACE;
        }
        AddRef();
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE PreDeleteItem(DWORD flags, IShellItem *) override
    {
        if ((flags & TSF_DELETE_RECYCLE_IF_POSSIBLE) == 0) {
            wouldDestroy = true;
            return E_ABORT;
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE PostDeleteItem(DWORD, IShellItem *, HRESULT result, IShellItem *newlyCreated) override
    {
        deleteResult = result;
        if (newlyCreated) {
            LPWSTR name = nullptr;
            if (SUCCEEDED(newlyCreated->GetDisplayName(SIGDN_FILESYSPATH, &name)) && name) {
                location = QString::fromWCharArray(name);
                CoTaskMemFree(name);
            }
        }
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE StartOperations() override
    {
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE FinishOperations(HRESULT) override
    {
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE PreRenameItem(DWORD, IShellItem *, LPCWSTR) override
    {
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE PostRenameItem(DWORD, IShellItem *, LPCWSTR, HRESULT, IShellItem *) override
    {
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE PreMoveItem(DWORD, IShellItem *, IShellItem *, LPCWSTR) override
    {
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE PostMoveItem(DWORD, IShellItem *, IShellItem *, LPCWSTR, HRESULT, IShellItem *) override
    {
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE PreCopyItem(DWORD, IShellItem *, IShellItem *, LPCWSTR) override
    {
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE PostCopyItem(DWORD, IShellItem *, IShellItem *, LPCWSTR, HRESULT, IShellItem *) override
    {
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE PreNewItem(DWORD, IShellItem *, LPCWSTR) override
    {
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE PostNewItem(DWORD, IShellItem *, LPCWSTR, LPCWSTR, DWORD, HRESULT, IShellItem *) override
    {
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE UpdateProgress(UINT, UINT) override
    {
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE ResetTimer() override
    {
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE PauseTimer() override
    {
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE ResumeTimer() override
    {
        return S_OK;
    }

private:
    ULONG _ref = 1;
};

bool moveToRecycleBin(const QString &absolutePath, QString *location, QString *error)
{
    const auto comResult = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    const auto uninitialize = qScopeGuard([comResult] {
        if (SUCCEEDED(comResult)) {
            CoUninitialize();
        }
    });

    IFileOperation *operation = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOperation, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&operation)))) {
        *error = u"The Recycle Bin is not available"_s;
        return false;
    }
    const auto releaseOperation = qScopeGuard([operation] {
        operation->Release();
    });
    operation->SetOperationFlags(FOF_ALLOWUNDO | FOFX_RECYCLEONDELETE | FOF_NOCONFIRMATION | FOF_SILENT | FOF_NOERRORUI | FOFX_EARLYFAILURE);

    IShellItem *item = nullptr;
    const auto nativePath = QDir::toNativeSeparators(absolutePath);
    if (FAILED(SHCreateItemFromParsingName(reinterpret_cast<const wchar_t *>(nativePath.utf16()), nullptr, IID_PPV_ARGS(&item)))) {
        *error = u"The item could not be opened for the Recycle Bin"_s;
        return false;
    }
    const auto releaseItem = qScopeGuard([item] {
        item->Release();
    });

    auto sink = new RecycleOnlySink;
    const auto releaseSink = qScopeGuard([sink] {
        sink->Release();
    });
    if (FAILED(operation->DeleteItem(item, sink))) {
        *error = u"The Recycle Bin refused the item"_s;
        return false;
    }
    const auto performResult = operation->PerformOperations();
    if (sink->wouldDestroy) {
        *error = u"The Recycle Bin cannot keep this item"_s;
        return false;
    }
    if (FAILED(performResult) || FAILED(sink->deleteResult)) {
        *error = QString::fromStdString(std::system_category().message(static_cast<int>(FAILED(performResult) ? performResult : sink->deleteResult)));
        return false;
    }
    *location = sink->location;
    return true;
}
#else
bool moveToRecycleBin(const QString &absolutePath, QString *location, QString *error)
{
    QFile file(absolutePath);
    if (!file.moveToTrash()) {
        *error = file.errorString();
        return false;
    }
    *location = file.fileName();
    return true;
}
#endif

bool copyRecursively(const QString &source, const QString &destination, QString *error)
{
    const QFileInfo info(source);
    if (!info.isDir() || info.isSymLink()) {
        QFile file(source);
        if (!file.copy(destination)) {
            *error = file.errorString();
            return false;
        }
        return true;
    }
    if (!QDir().mkpath(destination)) {
        *error = u"Could not create %1"_s.arg(QDir::toNativeSeparators(destination));
        return false;
    }
    const auto entries = QDir(source).entryList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
    return std::ranges::all_of(entries, [&](const QString &name) {
        return copyRecursively(QDir(source).filePath(name), QDir(destination).filePath(name), error);
    });
}

QString uniqueBackupPath(const QString &syncFolderName, const QString &relativePath)
{
    const auto dayFolder = QDir(backupDirectory()).filePath(QDate::currentDate().toString(Qt::ISODate));
    const auto folderName = syncFolderName.isEmpty() ? u"Nextcloud"_s : syncFolderName;
    const auto base = QDir(QDir(dayFolder).filePath(folderName)).filePath(relativePath);
    if (!QFileInfo::exists(base)) {
        return base;
    }
    const QFileInfo baseInfo(base);
    for (auto counter = 2;; ++counter) {
        const auto suffix = baseInfo.completeSuffix();
        const auto name =
            suffix.isEmpty() ? u"%1 (%2)"_s.arg(baseInfo.fileName()).arg(counter) : u"%1 (%2).%3"_s.arg(baseInfo.baseName()).arg(counter).arg(suffix);
        const auto candidate = baseInfo.dir().filePath(name);
        if (!QFileInfo::exists(candidate)) {
            return candidate;
        }
    }
}

bool moveToBackup(const QString &absolutePath, const QString &syncFolderName, const QString &relativePath, QString *location, QString *error)
{
    const auto target = uniqueBackupPath(syncFolderName, relativePath);
    if (!QDir().mkpath(QFileInfo(target).absolutePath())) {
        *error = u"Could not create the backup folder %1"_s.arg(QDir::toNativeSeparators(QFileInfo(target).absolutePath()));
        return false;
    }
    if (QDir().rename(absolutePath, target)) {
        *location = target;
        return true;
    }
    // Different volumes: copy, and only remove the original once the copy is complete.
    if (!copyRecursively(absolutePath, target, error)) {
        FileSystem::removeRecursively(target);
        QFile::remove(target);
        return false;
    }
    const auto removed = QFileInfo(absolutePath).isDir() ? FileSystem::removeRecursively(absolutePath) : FileSystem::remove(absolutePath, error);
    if (!removed) {
        *error = u"Copied to %1 but could not remove the original"_s.arg(QDir::toNativeSeparators(target));
        return false;
    }
    *location = target;
    return true;
}

}

void setRecycleBinEnabled(const bool enabled)
{
    s_recycleBinEnabled = enabled;
}

bool recycleBinEnabled()
{
    return s_recycleBinEnabled;
}

void setBackupDirectory(const QString &path)
{
    QMutexLocker lock(&s_backupDirectoryMutex);
    s_backupDirectory = path;
}

QString backupDirectory()
{
    QMutexLocker lock(&s_backupDirectoryMutex);
    if (s_backupDirectory.isEmpty()) {
        return QDir(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)).filePath(u"deleted-by-sync"_s);
    }
    return s_backupDirectory;
}

Result preserve(const QString &absolutePath, const QString &syncFolderName, const QString &relativePath)
{
    auto result = Result{};
    if (!FileSystem::fileExists(absolutePath)) {
        result.method = Method::Removed;
        return result;
    }

    const auto parentPermissions = FileSystem::FilePermissionsRestore{QFileInfo(absolutePath).absolutePath(), FileSystem::FolderPermissions::ReadWrite};

    QString recycleError;
    if (recycleBinEnabled()) {
        if (moveToRecycleBin(absolutePath, &result.location, &recycleError)) {
            result.method = Method::RecycleBin;
            return result;
        }
        qCWarning(lcLocalDeletion) << "Recycle Bin refused" << absolutePath << recycleError << "- using the backup folder";
        if (!FileSystem::fileExists(absolutePath)) {
            // Some shells report an error after the item was already recycled.
            result.method = Method::RecycleBin;
            return result;
        }
    }

    QString backupError;
    if (moveToBackup(absolutePath, syncFolderName, relativePath, &result.location, &backupError)) {
        result.method = Method::Backup;
        return result;
    }

    result.method = Method::Failed;
    result.error = recycleError.isEmpty() ? backupError : QString(recycleError + u"; "_s + backupError);
    qCWarning(lcLocalDeletion) << "Could not move" << absolutePath << "out of the sync folder, keeping it:" << result.error;
    return result;
}

Result removeWithoutData(const QString &absolutePath)
{
    auto result = Result{};
    const auto parentPermissions = FileSystem::FilePermissionsRestore{QFileInfo(absolutePath).absolutePath(), FileSystem::FolderPermissions::ReadWrite};
    const auto removed = FileSystem::isDir(absolutePath) ? QDir(absolutePath).rmdir(absolutePath) : FileSystem::remove(absolutePath, &result.error);
    if (removed || !FileSystem::fileExists(absolutePath)) {
        result.method = Method::Removed;
    }
    return result;
}

bool matchesRecord(const QString &absolutePath, const SyncJournalFileRecord &record)
{
    if (!record.isValid()) {
        return false;
    }
    const QFileInfo info(absolutePath);
    if (record.isDirectory()) {
        return info.isDir();
    }
    if (info.isDir()) {
        return false;
    }
    if (FileSystem::getSize(absolutePath) != record._fileSize || FileSystem::getModTime(absolutePath) != record._modtime) {
        return false;
    }
    auto inode = quint64{0};
    if (record._inode != 0 && FileSystem::getInode(absolutePath, &inode) && inode != 0 && inode != record._inode) {
        return false;
    }
    return true;
}

Plan planFolderRemoval(const QString &syncRoot, const QString &relativeFolder, const RecordLookup &lookup, const DisposableCheck &isDisposable)
{
    auto plan = Plan{};
    QSet<QString> foldersWithKeptItems;

    const auto markKept = [&](const QString &relativePath) {
        plan.keep.append(relativePath);
        auto folder = relativePath;
        while (folder.size() > relativeFolder.size()) {
            folder = folder.left(std::max<qsizetype>(folder.lastIndexOf(u'/'), 0));
            foldersWithKeptItems.insert(folder);
        }
        foldersWithKeptItems.insert(relativeFolder);
    };

    const auto root = QDir(syncRoot);
    QStringList allEntries;
    QDirIterator it(root.filePath(relativeFolder), QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const auto absolutePath = it.next();
        const auto relativePath = root.relativeFilePath(absolutePath);
        allEntries.append(relativePath);

        const auto isDirectory = it.fileInfo().isDir() && !it.fileInfo().isSymLink();
        if (isDisposable(relativePath, isDirectory)) {
            continue;
        }
        const auto record = lookup(relativePath);
        if (!record || !record->isValid() || !matchesRecord(absolutePath, *record)) {
            markKept(relativePath);
        }
    }

    plan.keptFolders = QStringList(foldersWithKeptItems.cbegin(), foldersWithKeptItems.cend());
    std::ranges::sort(plan.keptFolders);

    if (plan.keep.isEmpty()) {
        plan.removable.append(relativeFolder);
        return plan;
    }

    const auto keepSet = QSet<QString>(plan.keep.cbegin(), plan.keep.cend());
    for (const auto &entry : std::as_const(allEntries)) {
        if (keepSet.contains(entry) || foldersWithKeptItems.contains(entry)) {
            continue;
        }
        const auto parent = entry.left(std::max<qsizetype>(entry.lastIndexOf(u'/'), 0));
        // Only the outermost removable entry is listed: its contents go with it.
        if (foldersWithKeptItems.contains(parent)) {
            plan.removable.append(entry);
        }
    }
    std::ranges::sort(plan.keep);
    std::ranges::sort(plan.removable);
    return plan;
}

}
