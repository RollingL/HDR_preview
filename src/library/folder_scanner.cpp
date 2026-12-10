#include "folder_scanner.h"
#include "library.h"
#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QPointer>
#include <QThreadPool>
#include <QTimeZone>

namespace hdr {

ScanResult scanFolder(const QString &path, const std::atomic_bool &cancelled)
{
    ScanResult result;
    const QDir root(path);
    if (!root.exists() || !root.isReadable())
        return result;
    result.reachable = true;
    result.directories.append(normalizedPath(path));

    QDirIterator it(path, QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::Readable,
                    QDirIterator::Subdirectories);
    while (it.hasNext() && !cancelled.load(std::memory_order_relaxed)) {
        const QFileInfo info = it.nextFileInfo();
        if (info.isDir()) {
            result.directories.append(normalizedPath(info.absoluteFilePath()));
            continue;
        }
        const QString suffix = info.suffix().toLower();
        if (suffix != "hdr" && suffix != "exr")
            continue;
        result.files.append({normalizedPath(info.absoluteFilePath()), info.size(),
                             info.lastModified(QTimeZone::UTC).toMSecsSinceEpoch()});
    }
    // The folder may have gone away half-way through (network drive unplugged).
    // Reporting a partial list would make present files look deleted.
    if (cancelled.load() || !QDir(path).exists())
        result.reachable = false;
    return result;
}

FolderScanner::FolderScanner(QObject *parent)
    : QObject(parent), cancelled_(std::make_shared<std::atomic_bool>(false))
{
    qRegisterMetaType<hdr::ScanResult>();
}

FolderScanner::~FolderScanner()
{
    *cancelled_ = true;
}

void FolderScanner::scan(qint64 folderId, const QString &path)
{
    if (running_.contains(folderId))
        return;
    running_.insert(folderId);
    if (running_.size() == 1)
        emit busyChanged();
    const QPointer<FolderScanner> self(this);
    const auto cancelled = cancelled_;
    QThreadPool::globalInstance()->start([=] {
        ScanResult result = scanFolder(path, *cancelled);
        QMetaObject::invokeMethod(qApp, [=] {
            if (!self)
                return;
            self->running_.remove(folderId);
            emit self->finished(folderId, result);
            if (self->running_.isEmpty())
                emit self->busyChanged();
        });
    });
}

} // namespace hdr
