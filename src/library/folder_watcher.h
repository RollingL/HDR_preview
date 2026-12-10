#pragma once
#include <QFileSystemWatcher>
#include <QHash>
#include <QObject>
#include <QSet>
#include <QTimer>

namespace hdr {

// Notices when files are added to or removed from watched folders and asks
// for a rescan, a moment after the changes settle.
class FolderWatcher : public QObject {
    Q_OBJECT
public:
    explicit FolderWatcher(QObject *parent = nullptr);

    // Replaces the set of directories watched on behalf of `folderId`.
    void watch(qint64 folderId, const QStringList &directories);
    void forget(qint64 folderId);
    void setDelay(int milliseconds) { delay_.setInterval(milliseconds); }

signals:
    void changed(qint64 folderId);

private:
    void directoryChanged(const QString &directory);

    QFileSystemWatcher watcher_;
    QHash<QString, qint64> owner_; // watched directory -> folder id
    QSet<qint64> dirty_;
    QTimer delay_;
};

} // namespace hdr
