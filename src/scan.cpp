#include "scan.h"
#include <QtConcurrent>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QSet>
namespace hdr {
ScanService::ScanService(QObject *p):QObject(p) { connect(&watcher_,&QFutureWatcher<void>::finished,this,[this]{ emit finished(cancel_ && *cancel_); }); }
ScanService::~ScanService() { cancel(); watcher_.waitForFinished(); }
void ScanService::cancel() { if(cancel_) *cancel_=true; }
void ScanService::start(const QStringList &roots,const QStringList &excluded,const Entries &known) {
    if(busy()) return; cancel_=std::make_shared<std::atomic_bool>(false); auto stop=cancel_;
    watcher_.setFuture(QtConcurrent::run([this,roots,excluded,known,stop]{
        QSet<QString> visited, seen; QStringList unavailableRoots; int count=0, errors=0; Entries batchEntries;
        QStringList normalizedExcluded; for(const auto &x:excluded) normalizedExcluded << normalizedPath(x);
        auto excludedPath=[&](const QString &p){ for(const auto &x:normalizedExcluded) if(inside(p,x)) return true; return false; };
        QStringList queue=roots;
        while(!queue.isEmpty() && !*stop) {
            auto path=normalizedPath(queue.takeLast()); if(visited.contains(path) || excludedPath(path)) continue; visited.insert(path);
            QFileInfo dir(path);
            if(!dir.exists() || !dir.isDir() || !dir.isReadable()) { unavailableRoots << path; ++errors; continue; }
            QDirIterator it(path,QDir::AllEntries|QDir::NoDotAndDotDot|QDir::Hidden|QDir::System,QDirIterator::NoIteratorFlags);
            while(it.hasNext() && !*stop) {
                it.next(); auto info=it.fileInfo();
                if(info.isSymLink()) continue;
                auto p=normalizedPath(info.absoluteFilePath()); if(excludedPath(p)) continue;
                if(info.isDir()) { queue << p; continue; }
                auto suffix=info.suffix().toLower(); if(!info.isFile() || (suffix!="hdr" && suffix!="exr") || seen.contains(p)) continue;
                seen.insert(p); Entry e; e.path=p; e.format=suffix; e.size=info.size(); e.modified=info.lastModified().toMSecsSinceEpoch(); e.version=fileVersion(p);
                batchEntries << e; ++count;
                if(batchEntries.size()>=64) { emit batch(batchEntries); batchEntries.clear(); emit progress(count,errors); }
            }
        }
        if(!batchEntries.isEmpty()) emit batch(batchEntries);
        if(!*stop) for(const auto &e:known) {
            if(seen.contains(e.path) || excludedPath(e.path)) continue;
            bool offline=false; for(const auto &p:unavailableRoots) if(inside(e.path,p)) offline=true;
            QFileInfo f(e.path);
            if(offline) emit unavailable(e.path,"offline","位置不可用或目录无读取权限；已保留索引与收藏");
            else if(!f.exists()) emit unavailable(e.path,"missing","文件已移走或删除");
        }
        emit progress(count,errors);
    }));
}
}
