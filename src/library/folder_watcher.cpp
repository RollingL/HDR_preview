#include "folder_watcher.h"

namespace hdr {

namespace {
// Operating systems limit how many directories one program may watch.
constexpr int MaximumWatchedDirectories = 4000;
}

FolderWatcher::FolderWatcher(QObject *parent) : QObject(parent)
{
    delay_.setSingleShot(true);
    delay_.setInterval(1500);
    connect(&watcher_, &QFileSystemWatcher::directoryChanged, this, &FolderWatcher::directoryChanged);
    connect(&delay_, &QTimer::timeout, this, [this] {
        const QSet<qint64> folders = std::exchange(dirty_, {});
        for (qint64 folderId : folders)
            emit changed(folderId);
    });
}

void FolderWatcher::watch(qint64 folderId, const QStringList &directories)
{
    forget(folderId);
    QStringList added;
    for (const QString &directory : directories) {
        if (owner_.size() >= MaximumWatchedDirectories)
            break;
        // Already watched for a folder that a new parent folder has absorbed
        // since: from now on changes there are reported for this folder.
        if (const auto known = owner_.find(directory); known != owner_.end()) {
            *known = folderId;
            continue;
        }
        owner_.insert(directory, folderId);
        added.append(directory);
    }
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

void FolderWatcher::directoryChanged(const QString &directory)
{
    const auto it = owner_.constFind(directory);
    if (it == owner_.constEnd())
        return;
    dirty_.insert(*it);
    delay_.start(); // Restart: wait until a burst of changes (a big copy) calms down.
}

} // namespace hdr
