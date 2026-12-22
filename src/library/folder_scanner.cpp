#include "folder_scanner.h"
#include "library.h"
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QPointer>
#include <QThreadPool>
#include <QTimeZone>
#include <filesystem>

namespace hdr {

namespace {

std::filesystem::path nativePath(const QString &path)
{
    return std::filesystem::path(path.toStdU16String());
}

QString qtPath(const std::filesystem::path &path)
{
    return normalizedPath(QString::fromStdU16String(path.u16string()));
}

ScannedFile describe(const std::filesystem::directory_entry &entry, const QString &path)
{
#ifdef Q_OS_WIN
    // Windows hands over size and time together with the name. Asking for them
    // file by file means one more question to the server for each on a network
    // drive, thousands of them after every return to the window.
    std::error_code sizeError, timeError;
    const auto size = entry.file_size(sizeError);
    const auto time = entry.last_write_time(timeError);
    if (!sizeError && !timeError && !entry.is_symlink(sizeError)) {
        // Counted from 1601, in steps of 100 nanoseconds.
        const qint64 ticks = time.time_since_epoch().count();
        return {path, qint64(size), ticks / 10000 - 11644473600000};
    }
#else
    Q_UNUSED(entry);
#endif
    const QFileInfo info(path);
    return {path, info.size(), info.lastModified(QTimeZone::UTC).toMSecsSinceEpoch()};
}

// Lists one folder and descends into its sub-folders. A folder that cannot be
// opened is recorded instead of being skipped silently: otherwise everything
// inside it would look deleted.
void walk(const std::filesystem::path &directory, const std::atomic_bool &cancelled, const QStringList &excluded,
          ScanResult &result)
{
    if (excluded.contains(qtPath(directory), Qt::CaseInsensitive))
        return;
    std::error_code error;
    std::filesystem::directory_iterator it(directory, error);
    if (error) {
        result.unreadable.append(qtPath(directory));
        return;
    }
    result.directories.append(qtPath(directory));
    const std::filesystem::directory_iterator end;
    while (it != end && !cancelled.load(std::memory_order_relaxed)) {
        const std::filesystem::directory_entry &entry = *it;
        std::error_code ignored;
        // Links to folders are not followed, so a link cycle cannot trap the scan.
        if (entry.is_directory(ignored) && !entry.is_symlink(ignored)) {
            walk(entry.path(), cancelled, excluded, result);
        } else if (entry.is_regular_file(ignored)) {
            const QString path = qtPath(entry.path());
            if (path.endsWith(".hdr", Qt::CaseInsensitive) || path.endsWith(".exr", Qt::CaseInsensitive)) {
                result.files.append(describe(entry, path));
            }
        }
        it.increment(error);
        if (error) {
            // The listing broke off half-way: the rest of this folder is unknown.
            result.directories.removeAll(qtPath(directory));
            result.unreadable.append(qtPath(directory));
            return;
        }
    }
}

} // namespace

ScanResult scanFolder(const QString &path, const std::atomic_bool &cancelled, const QStringList &excluded)
{
    ScanResult result;
    const QString root = normalizedPath(path);
    walk(nativePath(root), cancelled, excluded, result);
    // The folder itself could not be opened, or went away half-way through
    // (network drive unplugged): report nothing rather than a partial list.
    result.reachable = !result.unreadable.contains(root) && !cancelled.load() && QDir(path).exists();
    if (!result.reachable) {
        result.files.clear();
        result.directories.clear();
        result.unreadable.clear();
    }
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

void FolderScanner::scan(qint64 folderId, const QString &path, const QStringList &excluded)
{
    const QString key = QString::number(folderId) + '|' + path;
    if (running_.contains(key)) {
        again_.insert(key, excluded);
        return;
    }
    running_.insert(key);
    if (running_.size() == 1)
        emit busyChanged();
    start(folderId, path, key, excluded);
}

void FolderScanner::start(qint64 folderId, const QString &path, const QString &key, const QStringList &excluded)
{
    const QPointer<FolderScanner> self(this);
    const auto cancelled = cancelled_;
    QThreadPool::globalInstance()->start([=] {
        ScanResult result = scanFolder(path, *cancelled, excluded);
        QMetaObject::invokeMethod(qApp, [=] {
            if (!self)
                return;
            // Asked for again meanwhile: this result may rest on old exclusions.
            if (const auto repeat = self->again_.constFind(key); repeat != self->again_.constEnd()) {
                const QStringList newest = *repeat;
                self->again_.erase(repeat);
                self->start(folderId, path, key, newest);
                return;
            }
            self->running_.remove(key);
            emit self->finished(folderId, path, result);
            if (self->running_.isEmpty())
                emit self->busyChanged();
        });
    });
}

} // namespace hdr
