#include "folder_watcher.h"
#include "library.h"
#include <utility>

namespace hdr {

FolderWatcher::FolderWatcher(QObject *parent) : QObject(parent)
{
    delay_.setSingleShot(true);
    delay_.setInterval(1500);
    connect(&delay_, &QTimer::timeout, this, [this] {
        const QSet<qint64> folders = std::exchange(dirty_, {});
        for (qint64 folderId : folders)
            emit changed(folderId);
    });
#ifndef Q_OS_WIN
    connect(&watcher_, &QFileSystemWatcher::directoryChanged, this, [this](const QString &directory) {
        if (const auto it = owner_.constFind(directory); it != owner_.constEnd())
            noteChange(*it);
    });
#endif
}

void FolderWatcher::noteChange(qint64 folderId)
{
    if (dirty_.isEmpty())
        waiting_.start();
    dirty_.insert(folderId);
    // Restart: wait until a burst of changes (a big copy) calms down. But not
    // for ever: a program that keeps writing files would hold up every folder.
    constexpr int LongestWait = 20; // times the usual delay, so half a minute
    if (!delay_.isActive() || waiting_.elapsed() < qint64(delay_.interval()) * LongestWait)
        delay_.start();
}

#ifdef Q_OS_WIN

void FolderWatcher::watch(qint64 folderId, const QStringList &directories, const QStringList &excluded)
{
    if (directories.isEmpty())
        return;
    const QString root = directories.first();
    // This happens after every scan, and nearly always nothing is different.
    const auto known = watches_.find(folderId);
    if (known != watches_.end() && known->second->folder() == root && known->second->alive()) {
        known->second->setIgnored(excluded);
        return;
    }
    // Folders inside this one have become part of it: from now on changes
    // there are reported for this folder.
    std::erase_if(watches_, [&](const auto &entry) {
        return entry.first == folderId || isInside(entry.second->folder(), root);
    });
    auto watch = std::make_unique<TreeWatch>(root);
    watch->setIgnored(excluded);
    connect(watch.get(), &TreeWatch::changed, this, [this, folderId] { noteChange(folderId); });
    watches_.emplace(folderId, std::move(watch));
}

void FolderWatcher::forget(qint64 folderId)
{
    watches_.erase(folderId);
    dirty_.remove(folderId);
}

#else

namespace {
// Operating systems limit how many directories one program may watch.
constexpr int MaximumWatchedDirectories = 4000;
}

// `directories` does not contain the excluded ones, so they are not watched.
void FolderWatcher::watch(qint64 folderId, const QStringList &directories, const QStringList &)
{
    // This happens after every scan, and nearly always nothing is different.
    const QSet<QString> wanted(directories.begin(), directories.end());
    QStringList removed;
    for (auto it = owner_.begin(); it != owner_.end();) {
        if (it.value() == folderId && !wanted.contains(it.key())) {
            removed.append(it.key());
            it = owner_.erase(it);
        } else {
            ++it;
        }
    }
    QStringList added;
    for (const QString &directory : directories) {
        // Already watched, perhaps for a folder that a new parent folder has
        // absorbed since: from now on changes there are reported for this one.
        if (const auto known = owner_.find(directory); known != owner_.end()) {
            *known = folderId;
            continue;
        }
        if (owner_.size() >= MaximumWatchedDirectories)
            continue;
        owner_.insert(directory, folderId);
        added.append(directory);
    }
    // The system drops a directory that was deleted; watching it again under
    // the same name takes a fresh start.
    const QStringList present = watcher_.directories();
    const QSet<QString> watched(present.begin(), present.end());
    for (const QString &directory : directories) {
        if (owner_.contains(directory) && !watched.contains(directory) && !added.contains(directory))
            added.append(directory);
    }
    if (!removed.isEmpty())
        watcher_.removePaths(removed);
    if (!added.isEmpty())
        watcher_.addPaths(added);
}

void FolderWatcher::forget(qint64 folderId)
{
    QStringList removed;
    for (auto it = owner_.begin(); it != owner_.end();) {
        if (it.value() == folderId) {
            removed.append(it.key());
            it = owner_.erase(it);
        } else {
            ++it;
        }
    }
    if (!removed.isEmpty())
        watcher_.removePaths(removed);
    dirty_.remove(folderId);
}

#endif

} // namespace hdr
