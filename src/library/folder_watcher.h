#pragma once
#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QSet>
#include <QStringList>
#include <QTimer>
#ifdef Q_OS_WIN
#include "tree_watch_win.h"
#include <memory>
#include <unordered_map>
#else
#include <QFileSystemWatcher>
#endif

namespace hdr {

// Notices when files are added to or removed from watched folders and asks
// for a rescan, a moment after the changes settle.
class FolderWatcher : public QObject {
    Q_OBJECT
public:
    explicit FolderWatcher(QObject *parent = nullptr);

    // Watches a library folder: `directories` are the folder itself, which
    // comes first, and all of its sub-folders as they are now, without those
    // that the user has `excluded`.
    void watch(qint64 folderId, const QStringList &directories, const QStringList &excluded = {});
    void forget(qint64 folderId);
    void setDelay(int milliseconds) { delay_.setInterval(milliseconds); }

signals:
    void changed(qint64 folderId);

private:
    void noteChange(qint64 folderId);

#ifdef Q_OS_WIN
    std::unordered_map<qint64, std::unique_ptr<TreeWatch>> watches_;
#else
    QFileSystemWatcher watcher_;
    QHash<QString, qint64> owner_; // watched directory -> folder id
#endif
    QSet<qint64> dirty_;
    QTimer delay_;
    QElapsedTimer waiting_; // since the first change that was not reported yet
};

} // namespace hdr
