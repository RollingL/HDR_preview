#pragma once
#include "types.h"
#include <QObject>
#include <QProcess>
#include <QTimer>
#include <QTemporaryDir>
#include <QQueue>
#include <QFutureWatcher>
#include <QLockFile>
#include <atomic>
namespace hdr {
class DecodeService : public QObject {
    Q_OBJECT
public:
    explicit DecodeService(const QString &cacheDirectory,QObject *parent=nullptr);
    ~DecodeService();
    // Applies to subsequently started jobs; zero/negative deadlines are rejected.
    void setWorkerTimeout(int milliseconds);
    quint64 request(const Entry &entry,bool preview=false,const QRect &region={});
    quint64 requestFull(const Entry &entry,const QStringList &managedRoots={});
    void cancelPreview();
    void cancelAll();
    QString cacheDirectory() const { return cache_; }
    bool isIdle() const { return !active_.id && !reading_ && queue_.isEmpty() && !maintenanceBusy_ && pendingTrimLimit_<0; }
    void setCacheDirectory(const QString &directory);
    QString thumbnailPath(const Entry &entry) const;
    void clearCache();
    void trimCache(qint64 limit=5LL*1024*1024*1024);
signals:
    void started(quint64 id);
    void ready(const hdr::DecodeResult &result);
private:
    struct Job { quint64 id=0; Entry entry; bool preview=false; QRect region; bool full=false; QStringList managedRoots{}; };
    void startNext();
    void complete(int code,QProcess::ExitStatus status);
    void deliver(DecodeResult result);
    void releaseJob();
    QFutureWatcher<DecodeResult> reader_;
    QFutureWatcher<void> maintenance_;
    bool maintenanceBusy_=false;
    int completedThumbnails_=0;
    qint64 pendingTrimLimit_=-1;
    std::shared_ptr<std::atomic_bool> readCanceled_;
    bool reading_=false;
    QString cache_;
    QProcess process_;
    QTimer timeout_;
    QQueue<Job> queue_;
    Job active_;
    quint64 serial_=0;
    bool canceled_=false,timedOut_=false;
    std::unique_ptr<QLockFile> jobOwner_;
    std::unique_ptr<QTemporaryDir> temp_;
};
}
