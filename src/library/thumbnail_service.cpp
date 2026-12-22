#include "thumbnail_service.h"
#include "thumbnail_worker.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QRegularExpression>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QThread>
#include <algorithm>
#include <utility>

namespace hdr {

namespace {
QString workerProgram;
}

ThumbnailService::ThumbnailService(const QString &cacheDirectory, QObject *parent)
    : QObject(parent), cacheDirectory_(cacheDirectory),
      // .hdr decoding is single-threaded, so several workers pay off on big CPUs.
      workerCount_(std::clamp(QThread::idealThreadCount() / 4, 2, 16))
{
    QDir().mkpath(cacheDirectory_);
    idle_.setSingleShot(true);
    idle_.setInterval(30000);
    connect(&idle_, &QTimer::timeout, this, &ThumbnailService::dismissIdleWorkers);
}

ThumbnailService::~ThumbnailService()
{
    stopWorkers();
}

void ThumbnailService::stopWorkers()
{
    for (auto &worker : workers_) {
        worker->process.disconnect(this);
        worker->timeout.stop();
        worker->process.closeWriteChannel();
        worker->process.kill();
        worker->process.waitForFinished(3000);
    }
    workers_.clear();
}

bool ThumbnailService::clearCache(QStringList *problems)
{
    // Nothing may still be writing into the folder while it is emptied.
    queue_.clear();
    queued_.clear();
    newer_.clear();
    stopWorkers();
    active_ = 0;
    emit pendingChanged();

    QStringList found;
    const QFileInfo folder(cacheDirectory_);
    // A link or junction would lead the deletion into somebody else's folder.
    if (folder.isSymLink() || folder.isJunction()) {
        found.append(QDir::toNativeSeparators(cacheDirectory_) + "：缓存文件夹是一个链接，没有清理");
    } else {
        // Only what this service writes: forty hex digits and ".png" (or
        // such a name with the six characters a half-written file carries),
        // and inside it a PNG picture or nothing yet.
        static const QRegularExpression ours("^[0-9a-f]{40}\\.png(\\.[A-Za-z0-9]{6})?$");
        static const QByteArray signature("\x89PNG\r\n\x1a\n", 8);
        const QDir directory(cacheDirectory_);
        for (const QFileInfo &entry : directory.entryInfoList(QDir::Files | QDir::Hidden | QDir::System)) {
            if (entry.isSymLink() || !ours.match(entry.fileName()).hasMatch())
                continue;
            QFile file(entry.filePath());
            if (!file.open(QIODevice::ReadOnly))
                continue;
            const QByteArray start = file.read(signature.size());
            file.close();
            if (!start.isEmpty() && start != signature)
                continue; // Named like a thumbnail, but something else.
            if (!QFile::remove(entry.filePath()))
                found.append(QDir::toNativeSeparators(entry.filePath()) + "：删不掉");
        }
    }
    if (problems)
        *problems = found;
    return found.isEmpty();
}

void ThumbnailService::setWorkerProgram(const QString &program)
{
    workerProgram = program;
}

QString ThumbnailService::cachePath(const Asset &asset) const
{
    return cachePathIn(cacheDirectory_, asset);
}

QString ThumbnailService::cachePathIn(const QString &cacheDirectory, const Asset &asset)
{
    // The key changes whenever the file does, so stale pictures are never shown.
    const QByteArray identity = asset.path.toLower().toUtf8() + '\n' + QByteArray::number(asset.size) + '\n'
        + QByteArray::number(asset.modified);
    const QString name = QString::fromLatin1(QCryptographicHash::hash(identity, QCryptographicHash::Sha1).toHex());
    return cacheDirectory + '/' + name + ".png";
}

bool ThumbnailService::isCached(const Asset &asset) const
{
    return QFileInfo::exists(cachePath(asset));
}

void ThumbnailService::request(const Asset &asset, bool urgent)
{
    const Job job{asset.id, asset.path, cachePath(asset)};
    if (const auto known = queued_.find(asset.id); known != queued_.end()) {
        if (*known != job.output) {
            // The file changed since it was queued. A waiting job simply reads
            // the new version; one that is running is followed by another.
            *known = job.output;
            bool waiting = false;
            for (Job &queuedJob : queue_) {
                if (queuedJob.assetId == asset.id) {
                    queuedJob = job;
                    waiting = true;
                }
            }
            if (!waiting)
                newer_.insert(asset.id, job);
        }
        if (urgent)
            prioritize(asset.id);
        return;
    }
    if (urgent)
        queue_.prepend(job);
    else
        queue_.append(job);
    queued_.insert(asset.id, job.output);
    emit pendingChanged();
    dispatch();
}

void ThumbnailService::prioritize(qint64 assetId)
{
    for (qsizetype i = 1; i < queue_.size(); ++i) {
        if (queue_[i].assetId == assetId) {
            queue_.move(i, 0);
            return;
        }
    }
}

void ThumbnailService::cancel(qint64 assetId)
{
    const qsizetype before = queue_.size();
    queue_.removeIf([&](const Job &job) { return job.assetId == assetId; });
    if (queue_.size() != before) {
        queued_.remove(assetId);
        emit pendingChanged();
    }
    if (newer_.remove(assetId)) {
        // Only the version being read right now is still on its way.
        for (const auto &worker : workers_) {
            if (worker->busy && worker->job.assetId == assetId)
                queued_[assetId] = worker->job.output;
        }
    }
}

ThumbnailService::Worker *ThumbnailService::idleWorker()
{
    for (auto &worker : workers_) {
        if (!worker->busy && !worker->leaving && worker->process.state() == QProcess::Running)
            return worker.get();
    }
    // Reuse a slot whose process has exited, or open a new one.
    Worker *slot = nullptr;
    for (auto &worker : workers_) {
        if (!worker->busy && worker->process.state() == QProcess::NotRunning)
            slot = worker.get();
    }
    if (!slot) {
        if (int(workers_.size()) >= workerCount_)
            return nullptr;
        workers_.push_back(std::make_unique<Worker>());
        slot = workers_.back().get();
        slot->process.setProcessChannelMode(QProcess::ForwardedErrorChannel);
        slot->timeout.setSingleShot(true);
        connect(&slot->process, &QProcess::readyReadStandardOutput, this, [this, slot] { readReplies(slot); });
        connect(&slot->process, &QProcess::finished, this, [this, slot] {
            workerStopped(slot, "读取进程意外退出，文件可能已损坏", false);
        });
        // A program that cannot be started never sends finished(), and there
        // is nothing to kill when the time is up. Queued, so the job that was
        // handed over right after start() is reported, one job per attempt;
        // the timer as receiver drops the call when the worker is gone.
        connect(&slot->process, &QProcess::errorOccurred, &slot->timeout, [this, slot](QProcess::ProcessError error) {
            if (error == QProcess::FailedToStart && slot->process.state() == QProcess::NotRunning)
                workerStopped(slot, "读取缩略图的内部进程启动不了", true);
        }, Qt::QueuedConnection);
        connect(&slot->timeout, &QTimer::timeout, this, [slot] {
            slot->timedOut = true;
            slot->process.kill(); // finished() follows and reports the job.
        });
    }
    const QString program = workerProgram.isEmpty() ? QCoreApplication::applicationFilePath() : workerProgram;
    slot->process.start(program, {ThumbnailWorkerSwitch});
    return slot;
}

void ThumbnailService::dispatch()
{
    if (!queue_.isEmpty())
        idle_.stop();
    while (!queue_.isEmpty()) {
        Worker *worker = idleWorker();
        if (!worker)
            return;
        worker->job = queue_.takeFirst();
        worker->busy = true;
        ++active_;
        const QJsonObject message{{"id", worker->job.assetId}, {"path", worker->job.path},
                                  {"output", worker->job.output}};
        worker->process.write(QJsonDocument(message).toJson(QJsonDocument::Compact) + '\n');
        worker->timeout.start(jobTimeout_);
    }
}

void ThumbnailService::finishJob(Worker *worker)
{
    worker->timeout.stop();
    worker->busy = false;
    --active_;
    queued_.remove(worker->job.assetId);
    // The file was replaced while this ran: now read what it has become.
    if (const auto next = newer_.constFind(worker->job.assetId); next != newer_.constEnd()) {
        queue_.append(*next);
        queued_.insert(next->assetId, next->output);
        newer_.erase(next);
    }
    worker->job = {};
    if (pending() == 0)
        idle_.start();
    emit pendingChanged();
}

void ThumbnailService::readReplies(Worker *worker)
{
    while (worker->process.canReadLine()) {
        const QJsonObject reply = QJsonDocument::fromJson(worker->process.readLine()).object();
        if (!worker->busy || reply["id"].toInteger() != worker->job.assetId)
            continue;
        const Job job = worker->job;
        finishJob(worker);
        timeouts_.remove(job.assetId);
        if (reply["ok"].toBool()) {
            emit ready(job.assetId, job.output, reply["width"].toInt(), reply["height"].toInt(),
                       reply["format"].toString(), reply["colors"].toString());
        } else {
            // The other codes ("corrupt", "unsupported") are about the file.
            static const QStringList circumstances{"missing", "permission", "interrupted", "cache", "internal"};
            emit failed(job.assetId, job.output, reply["message"].toString(),
                        circumstances.contains(reply["code"].toString()));
        }
    }
    dispatch();
}

int ThumbnailService::runningWorkers() const
{
    return int(std::count_if(workers_.begin(), workers_.end(), [](const auto &worker) {
        return worker->process.state() != QProcess::NotRunning;
    }));
}

void ThumbnailService::dismissIdleWorkers()
{
    for (auto &worker : workers_) {
        if (worker->busy || worker->process.state() != QProcess::Running)
            continue;
        worker->leaving = true;
        worker->process.closeWriteChannel(); // It ends when its input does.
    }
}

void ThumbnailService::workerStopped(Worker *worker, const QString &reason, bool temporary)
{
    worker->leaving = false;
    const bool timedOut = std::exchange(worker->timedOut, false);
    if (worker->busy) {
        const Job job = worker->job;
        finishJob(worker);
        if (timedOut) {
            // Most likely a drive that hangs. A file that never gets done must
            // not keep a worker busy for minutes after every scan, though.
            constexpr int Attempts = 3;
            const bool again = ++timeouts_[job.assetId] < Attempts;
            emit failed(job.assetId, job.output, "读取太久，没有完成", again);
        } else {
            emit failed(job.assetId, job.output, reason, temporary);
        }
    }
    dispatch();
}

} // namespace hdr
