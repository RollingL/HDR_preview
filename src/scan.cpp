#include "scan.h"
#include <QtConcurrent>
#include <QDir>
#include <QFileInfo>
#include <QTimeZone>
#include <QFile>
#include <QSet>
#include <filesystem>
namespace hdr {
namespace {
std::filesystem::path nativePath(const QString &p) {
#ifdef Q_OS_WIN
    return std::filesystem::path(p.toStdWString());
#else
    return std::filesystem::path(QFile::encodeName(p).constData());
#endif
}
QString qtPath(const std::filesystem::path &p) {
#ifdef Q_OS_WIN
    return QString::fromStdWString(p.native());
#else
    return QFile::decodeName(p.native().c_str());
#endif
}
}
ScanService::ScanService(QObject *p):QObject(p) { connect(&watcher_,&QFutureWatcher<void>::finished,this,[this]{ emit finished(cancel_ && *cancel_); }); }
ScanService::~ScanService() { cancel(); watcher_.waitForFinished(); }
void ScanService::cancel() { if(cancel_) *cancel_=true; }
void ScanService::start(const QStringList &roots,const QStringList &excluded,const Entries &known) {
    if(busy()) return;
    cancel_=std::make_shared<std::atomic_bool>(false); auto stop=cancel_;
    watcher_.setFuture(QtConcurrent::run([this,roots,excluded,known,stop]{
        QSet<QString> visited, seen; QStringList unavailableRoots, normalizedRoots; int count=0, errors=0; Entries batchEntries;
        QStringList normalizedExcluded; for(const auto &x:excluded) normalizedExcluded << normalizedPath(x);
        for(const auto &r:roots) normalizedRoots << normalizedPath(r);
        auto excludedPath=[&](const QString &p){ for(const auto &x:normalizedExcluded) if(inside(p,x)) return true; return false; };
        auto inaccessible=[&](const QString &p){ if(!unavailableRoots.contains(p)) { unavailableRoots << p; ++errors; } };
        QStringList queue=normalizedRoots;
        while(!queue.isEmpty() && !*stop) {
            const auto path=queue.takeLast(); if(visited.contains(path) || excludedPath(path)) continue; visited.insert(path);
            QFileInfo dir(path);
            if(!dir.exists() || !dir.isDir() || !dir.isReadable()) { inaccessible(path); continue; }
            std::error_code ec;
            std::filesystem::directory_iterator it(nativePath(path),ec), end;
            if(ec) { inaccessible(path); continue; }
            for(;it!=end && !*stop; it.increment(ec)) {
                if(ec) { inaccessible(path); break; }
                const QFileInfo info(qtPath(it->path()));
                // Junctions are directory aliases on Windows but are not always symbolic links.
                if(info.isSymLink() || info.isJunction()) continue;
                const auto p=normalizedPath(info.absoluteFilePath()); if(excludedPath(p)) continue;
                if(info.isDir()) { queue << p; continue; }
                const auto suffix=info.suffix().toLower(); if(!info.isFile() || (suffix!="hdr" && suffix!="exr") || seen.contains(p)) continue;
                seen.insert(p); Entry e; e.path=p; e.displayPath=displayPathForFile(info.absoluteFilePath()); e.format=suffix; e.size=info.size(); e.modified=info.lastModified(QTimeZone::UTC).toMSecsSinceEpoch(); e.version=fileVersion(p);
                batchEntries << e; ++count;
                if(batchEntries.size()>=64) { emit batch(batchEntries); batchEntries.clear(); emit progress(count,errors); }
            }
            // Some platforms set end and the error together when enumeration fails.
            if(ec) inaccessible(path);
        }
        if(!batchEntries.isEmpty()) emit batch(batchEntries);
        // An absent child directory is never visited by enumeration. Probe parents of
        // known entries separately, without changing the existing missing/offline
        // status reports. A missing file alone must not retire its readable folder.
        QStringList unavailableDirectories = unavailableRoots;
        QSet<QString> checkedParents;
        auto managedPath=[&](const QString &p){ for(const auto &r:normalizedRoots) if(inside(p,r)) return true; return false; };
        QStringList offline, missing;
        if(!*stop) for(const auto &e:known) {
            if(*stop) break;
            if(excludedPath(e.path) || !managedPath(e.path)) continue;
            const auto parent=normalizedPath(QFileInfo(e.path).absolutePath());
            if(managedPath(parent) && !excludedPath(parent) && !checkedParents.contains(parent)) {
                checkedParents.insert(parent);
                bool alreadyUnavailable=false;
                for(const auto &p:unavailableDirectories) if(inside(parent,p)) { alreadyUnavailable=true; break; }
                if(!alreadyUnavailable && !visited.contains(parent)) {
                    const QFileInfo info(parent);
                    std::error_code parentError;
                    const bool readable=info.isDir() && info.isReadable();
                    if(readable) { std::filesystem::directory_iterator probe(nativePath(parent),parentError); }
                    if(!readable || parentError) unavailableDirectories << parent;
                }
            }
            if(seen.contains(e.path)) continue;
            bool unavailable=false; for(const auto &p:unavailableRoots) if(inside(e.path,p)) unavailable=true;
            if(unavailable) { offline << e.path; continue; }
            std::error_code ec;
            const bool exists=std::filesystem::exists(nativePath(e.path),ec);
            if(ec) { offline << e.path; ++errors; }
            else if(!exists) missing << e.path;
        }
        auto report=[&](const QStringList &paths,const QString &status,const QString &message) {
            // Consumers should connect the batch signal for a single SQLite transaction.
            if(!paths.isEmpty()) emit unavailableBatch(paths,status,message);
            for(const auto &p:paths) emit unavailable(p,status,message);
        };
        if(!*stop) {
            report(offline,"offline","位置不可用或目录无读取权限；已保留索引与收藏");
            report(missing,"missing","文件已移走或删除");
            if(!*stop && !unavailableDirectories.isEmpty()) emit this->unavailableDirectories(unavailableDirectories);
        }
        emit progress(count,errors);
    }));
}
}
