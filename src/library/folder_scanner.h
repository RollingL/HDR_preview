#pragma once
#include "asset.h"
#include <QObject>
#include <QSet>
#include <atomic>
#include <memory>

namespace hdr {

struct ScanResult {
    bool reachable = false;        // false when the folder itself could not be opened
    QVector<ScannedFile> files;    // every .hdr / .exr below the folder
    QStringList directories;       // the folder and all of its sub-folders
    QStringList unreadable;        // sub-folders that could not be opened; their contents are unknown
};

// Walks a folder tree. Blocking; call it from a background thread.
// Sub-folders listed in `excluded` are not entered at all.
ScanResult scanFolder(const QString &path, const std::atomic_bool &cancelled, const QStringList &excluded = {});

// Runs scans in the background and reports each result on the caller's thread.
class FolderScanner : public QObject {
    Q_OBJECT
public:
    explicit FolderScanner(QObject *parent = nullptr);
    ~FolderScanner() override;

    // Starts a scan unless one for the same folder and path is already running.
    void scan(qint64 folderId, const QString &path, const QStringList &excluded = {});
    bool busy() const { return !running_.isEmpty(); }

signals:
    // `path` is what was scanned. Folder ids can be reused after a folder is
    // removed, so the receiver has to check that the id still means this path.
    void finished(qint64 folderId, const QString &path, const hdr::ScanResult &result);
    void busyChanged();

private:
    QSet<QString> running_; // "<id>|<path>"
    std::shared_ptr<std::atomic_bool> cancelled_;
};

} // namespace hdr

Q_DECLARE_METATYPE(hdr::ScanResult)
