#pragma once
#include "asset.h"
#include <QHash>
#include <QObject>
#include <QProcess>
#include <QTimer>
#include <QVector>
#include <memory>

namespace hdr {

// Produces and caches the small pictures shown in the library. The work
// happens in a few long-lived worker processes so that broken files cannot
// harm the app and many CPU cores are used.
class ThumbnailService : public QObject {
    Q_OBJECT
public:
    explicit ThumbnailService(const QString &cacheDirectory, QObject *parent = nullptr);
    ~ThumbnailService() override;

    static void setWorkerProgram(const QString &program);
    void setWorkerCount(int count) { workerCount_ = qMax(1, count); }
    void setJobTimeout(int milliseconds) { jobTimeout_ = milliseconds; }
    // How long workers without anything to do stay around.
    void setIdleTimeout(int milliseconds) { idle_.setInterval(milliseconds); }
    int runningWorkers() const;

    // Where the thumbnail of this exact file version lives (it may not exist yet).
    QString cachePath(const Asset &asset) const;
    // The same, usable from any thread.
    static QString cachePathIn(const QString &cacheDirectory, const Asset &asset);
    QString cacheDirectory() const { return cacheDirectory_; }
    bool isCached(const Asset &asset) const;

    // Queues the asset unless this version of its file is already queued. A
    // file that was replaced while its old version waits or is being read is
    // read again as it is now. `urgent` jobs go first.
    void request(const Asset &asset, bool urgent = false);
    // Moves an already queued asset to the front (it scrolled into view).
    void prioritize(qint64 assetId);
    void cancel(qint64 assetId);
    int pending() const { return int(queue_.size()) + active_; }

    // Stops all work, waits for the worker processes to exit and then deletes
    // the pictures this service made. Refuses (and deletes nothing) when the
    // cache folder is a link to somewhere else. Files that are not cache
    // pictures are left alone. Returns false and fills `problems` when
    // something could not be done.
    bool clearCache(QStringList *problems = nullptr);

signals:
    // `colors` is the picture's colour signature in its text form (see color_signature.h).
    void ready(qint64 assetId, const QString &file, int width, int height, const QString &format,
               const QString &colors);
    // `file` is the cache path the picture would have had: like in ready(), it
    // tells which version of the asset's file the result is about.
    // `temporary`: the circumstances were the problem (file out of reach, cache
    // not writable, drive too slow), not what is in the file. Trying again
    // later makes sense.
    void failed(qint64 assetId, const QString &file, const QString &message, bool temporary);
    void pendingChanged();

private:
    struct Job {
        qint64 assetId = 0;
        QString path;
        QString output;
    };
    struct Worker {
        QProcess process;
        QTimer timeout;
        Job job;
        bool busy = false;
        bool leaving = false; // told to exit, has not done so yet
        bool timedOut = false; // being stopped because its job took too long
    };

    void dispatch();
    Worker *idleWorker();
    void readReplies(Worker *worker);
    void workerStopped(Worker *worker, const QString &reason, bool temporary);
    void dismissIdleWorkers();
    void finishJob(Worker *worker);
    void stopWorkers();

    QString cacheDirectory_;
    int workerCount_;
    int jobTimeout_ = 120000;
    // Asset id -> how often in a row it took too long.
    QHash<qint64, int> timeouts_;
    QVector<Job> queue_;
    // Asset id -> cache path of the newest version asked for, while the asset
    // is in queue_ or being worked on.
    QHash<qint64, QString> queued_;
    // Versions asked for while an older one was being read: queued when that ends.
    QHash<qint64, Job> newer_;
    std::vector<std::unique_ptr<Worker>> workers_;
    int active_ = 0;
    // Sixteen workers keep a good deal of memory from the last big images.
    QTimer idle_;
};

} // namespace hdr
