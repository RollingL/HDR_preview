#include "scan.h"
#include "cache_store.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QSet>
#include <QTimeZone>

#include <cstdio>
#include <filesystem>
#include <utility>
#ifdef Q_OS_WIN
#include <fcntl.h>
#include <io.h>
#endif

namespace hdr {
namespace {
constexpr qint64 ScanMessageLimit = 64LL * 1024 * 1024;
constexpr int StallTimeoutMs = 30000;
constexpr int ReapGraceMs = 250;
constexpr qsizetype RetiringLimit = 2;
QString workerExecutable;

void reapScanProcess(QProcess *worker) {
    if (worker->state() == QProcess::NotRunning) {
        worker->deleteLater();
        return;
    }
    // QProcess's destructor waits. Keep termination and reaping separate from
    // the window in case the OS is still canceling filesystem I/O.
    QObject::connect(worker, &QProcess::started, worker, &QProcess::kill);
    QObject::connect(worker, &QProcess::finished, worker, &QObject::deleteLater);
    QObject::connect(worker, &QProcess::errorOccurred, worker, [worker](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) worker->deleteLater();
    });
    worker->kill();
}

QString scanProgram() {
    if (!workerExecutable.isEmpty()) return workerExecutable;
#ifdef Q_OS_WIN
    return QDir(QCoreApplication::applicationDirPath()).filePath("HDRShelf.exe");
#else
    return QDir(QCoreApplication::applicationDirPath()).filePath("HDRShelf");
#endif
}

std::filesystem::path nativePath(const QString &path) {
#ifdef Q_OS_WIN
    return std::filesystem::path(path.toStdWString());
#else
    return std::filesystem::path(QFile::encodeName(path).constData());
#endif
}

QString qtPath(const std::filesystem::path &path) {
#ifdef Q_OS_WIN
    return QString::fromStdWString(path.native());
#else
    return QFile::decodeName(path.native().c_str());
#endif
}

QStringList pathsFrom(const QJsonValue &value) {
    QStringList paths;
    const auto array = value.toArray();
    paths.reserve(array.size());
    for (const auto &path : array) paths.append(path.toString());
    return paths;
}

QJsonObject entryToJson(const Entry &entry) {
    QJsonObject row{
        {"path", entry.path}, {"display", entry.displayPath}, {"version", entry.version},
        {"format", entry.format}, {"size", entry.size}, {"modified", entry.modified}
    };
    if (entry.status == "ready") {
        row["width"] = entry.width;
        row["height"] = entry.height;
        row["channels"] = entry.channels;
        row["color"] = entry.color;
    }
    return row;
}

Entry entryFromJson(const QJsonObject &row) {
    Entry entry;
    entry.path = row["path"].toString();
    entry.displayPath = row["display"].toString();
    entry.version = row["version"].toString();
    entry.format = row["format"].toString();
    entry.size = row["size"].toInteger();
    entry.modified = row["modified"].toInteger();
    if (row.contains("width")) {
        entry.width = row["width"].toInt();
        entry.height = row["height"].toInt();
        entry.channels = row["channels"].toInt();
        entry.color = row["color"].toString();
        entry.status = "ready";
    }
    return entry;
}

bool send(QFile &output, const QJsonObject &message) {
    auto bytes = QJsonDocument(message).toJson(QJsonDocument::Compact);
    bytes.append('\n');
    return bytes.size() <= ScanMessageLimit && output.write(bytes) == bytes.size() && output.flush();
}

bool scanTree(const QJsonObject &request, QFile &output) {
    QStringList normalizedRoots, normalizedExcluded;
    QElapsedTimer heartbeat;
    heartbeat.start();
    auto alive = [&] {
        if (!heartbeat.hasExpired(1000)) return true;
        heartbeat.restart();
        return send(output, {{"tick", true}});
    };
    for (const auto &exclusion : pathsFrom(request["excluded"])) {
        if (!alive()) return false;
        normalizedExcluded.append(normalizedPath(exclusion));
    }
    for (const auto &root : pathsFrom(request["roots"])) {
        if (!alive()) return false;
        normalizedRoots.append(normalizedPath(root));
    }

    const auto thumbnailDirectory = request["thumbnailCache"].toString();
    QSet<QString> visited, seen;
    QStringList unavailableRoots;
    int count = 0, errors = 0;
    QJsonArray batch;
    auto sendBatch = [&] {
        if (!send(output, {{"batch", batch}, {"files", count}, {"errors", errors}})) return false;
        batch = {};
        heartbeat.restart();
        return true;
    };
    auto excludedPath = [&](const QString &path) {
        for (const auto &root : normalizedExcluded) if (inside(path, root)) return true;
        return false;
    };
    auto inaccessible = [&](const QString &path) {
        if (!unavailableRoots.contains(path)) {
            unavailableRoots.append(path);
            ++errors;
        }
    };
    QStringList queue = normalizedRoots;
    while (!queue.isEmpty()) {
        if (!alive()) return false;
        const auto path = queue.takeLast();
        if (visited.contains(path) || excludedPath(path)) continue;
        visited.insert(path);
        const QFileInfo dir(path);
        if (!dir.exists() || !dir.isDir() || !dir.isReadable()) {
            inaccessible(path);
            continue;
        }
        std::error_code error;
        std::filesystem::directory_iterator iterator(nativePath(path), error), end;
        if (error) {
            inaccessible(path);
            continue;
        }
        for (; iterator != end && !error; iterator.increment(error)) {
            if (!alive()) return false;
            const QFileInfo info(qtPath(iterator->path()));
            if (info.isSymLink() || info.isJunction()) continue;
            const auto absolute = info.absoluteFilePath();
            if (info.isDir()) {
                const auto directory = normalizedPath(absolute);
                if (!excludedPath(directory)) queue.append(directory);
                continue;
            }
            const auto suffix = info.suffix().toLower();
            if ((suffix != "hdr" && suffix != "exr") || !info.isFile()) continue;
            const auto key = normalizedPath(absolute);
            if (excludedPath(key) || seen.contains(key)) continue;
            seen.insert(key);
            Entry entry;
            entry.path = key;
#ifdef Q_OS_WIN
            entry.displayPath = displayPathForFile(absolute);
#else
            entry.displayPath = key;
#endif
            entry.format = suffix;
            entry.size = info.size();
            entry.modified = info.lastModified(QTimeZone::UTC).toMSecsSinceEpoch();
            entry.version = fileVersion(key);
            if (!thumbnailDirectory.isEmpty()) readCachedThumbnailMetadata(thumbnailDirectory, entry);
            batch.append(entryToJson(entry));
            ++count;
            if (batch.size() == 64 && !sendBatch()) return false;
        }
        // An enumeration error can also advance the iterator to its end.
        if (error) inaccessible(path);
    }
    if (!batch.isEmpty() && !sendBatch()) return false;

    // An absent child directory is never visited by enumeration. Probe parents of
    // known entries so an explicit refresh preserves its unavailable-directory rules.
    QStringList unavailableDirectories = unavailableRoots;
    QSet<QString> checkedParents;
    auto managedPath = [&](const QString &path) {
        for (const auto &root : normalizedRoots) if (inside(path, root)) return true;
        return false;
    };
    QStringList offline, missing;
    for (const auto &path : pathsFrom(request["known"])) {
        if (!alive()) return false;
        if (seen.contains(path) || excludedPath(path) || !managedPath(path)) continue;
        const auto parent = normalizedPath(QFileInfo(path).absolutePath());
        if (managedPath(parent) && !excludedPath(parent) && !checkedParents.contains(parent)) {
            checkedParents.insert(parent);
            bool alreadyUnavailable = false;
            for (const auto &directory : unavailableDirectories) {
                if (inside(parent, directory)) {
                    alreadyUnavailable = true;
                    break;
                }
            }
            if (!alreadyUnavailable && !visited.contains(parent)) {
                const QFileInfo info(parent);
                std::error_code error;
                const bool readable = info.isDir() && info.isReadable();
                if (readable) { std::filesystem::directory_iterator probe(nativePath(parent), error); }
                if (!readable || error) unavailableDirectories.append(parent);
            }
        }
        bool unavailable = false;
        for (const auto &directory : unavailableRoots) if (inside(path, directory)) unavailable = true;
        if (unavailable) {
            offline.append(path);
            continue;
        }
        std::error_code error;
        const bool exists = std::filesystem::exists(nativePath(path), error);
        if (error) {
            offline.append(path);
            ++errors;
        } else if (!exists) {
            missing.append(path);
        }
    }
    return send(output, {
        {"done", true}, {"files", count}, {"errors", errors},
        {"offline", QJsonArray::fromStringList(offline)}, {"missing", QJsonArray::fromStringList(missing)},
        {"directories", QJsonArray::fromStringList(unavailableDirectories)}
    });
}
}

int runScanWorker() {
#ifdef Q_OS_WIN
    if (_setmode(_fileno(stdin), _O_BINARY) == -1 || _setmode(_fileno(stdout), _O_BINARY) == -1) return 1;
#endif
    QFile input, output;
    if (!input.open(stdin, QIODevice::ReadOnly) || !output.open(stdout, QIODevice::WriteOnly)) return 1;
    QByteArray bytes;
    for (;;) {
        const auto chunk = input.read(64 * 1024);
        if (chunk.isEmpty()) break;
        if (bytes.size() + chunk.size() > ScanMessageLimit) return 1;
        bytes.append(chunk);
    }
    const auto request = QJsonDocument::fromJson(bytes).object();
    if (!request["roots"].isArray() || !request["excluded"].isArray() || !request["known"].isArray()) return 1;
    return scanTree(request, output) ? 0 : 1;
}

ScanService::ScanService(QObject *parent) : QObject(parent) {
    deadline_.setSingleShot(true);
    deadline_.setInterval(StallTimeoutMs);
    connect(&deadline_, &QTimer::timeout, this, [this] {
        stop(QString("扫描超过 %1 秒无进展，请检查目录与连接。").arg(deadline_.interval() / 1000.0));
    });
}

ScanService::~ScanService() {
    if (!process_) return;
    auto *worker = std::exchange(process_, nullptr);
    worker->disconnect(this);
    reapScanProcess(worker);
}

void ScanService::setWorkerExecutable(const QString &path) { workerExecutable = path; }

void ScanService::setWorkerTimeout(int milliseconds) {
    if (milliseconds > 0 && !busy()) deadline_.setInterval(milliseconds);
}

void ScanService::cancel() { stop(); }

void ScanService::stop(const QString &error) {
    if (!process_ || canceled_) return;
    canceled_ = true;
    error_ = error;
    deadline_.stop();
    const QPointer<QProcess> worker(process_);
    process_->kill();
    QTimer::singleShot(ReapGraceMs, this, [this, worker] {
        if (worker && process_ == worker) finish(worker);
    });
}

void ScanService::start(const QStringList &roots, const QStringList &exclusions, const Entries &known,
                        const QString &thumbnailCacheDirectory) {
    if (busy()) return;
    retiring_.removeIf([](const QPointer<QProcess> &worker) {
        return !worker || worker->state() == QProcess::NotRunning;
    });
    if (retiring_.size() >= RetiringLimit) {
        emit failed("旧扫描仍在由系统终止，请稍后重试。");
        emit finished(true);
        return;
    }
    QJsonArray knownPaths;
    for (const auto &entry : known) knownPaths.append(entry.path);
    const auto request = QJsonDocument(QJsonObject{
        {"roots", QJsonArray::fromStringList(roots)}, {"excluded", QJsonArray::fromStringList(exclusions)},
        {"known", knownPaths}, {"thumbnailCache", thumbnailCacheDirectory}
    }).toJson(QJsonDocument::Compact);

    canceled_ = false;
    error_.clear();
    completed_ = {};
    auto *worker = process_ = new QProcess;
    worker->setStandardErrorFile(QProcess::nullDevice());
    connect(worker, &QProcess::started, this, [this, worker, request] {
        if (canceled_) {
            worker->kill();
            return;
        }
        if (request.size() > ScanMessageLimit || worker->write(request) != request.size()) {
            stop("无法提交目录扫描请求。");
            return;
        }
        worker->closeWriteChannel();
    });
    connect(worker, &QProcess::readyReadStandardOutput, this, [this, worker] { readOutput(worker); });
    connect(worker, &QProcess::finished, this, [this, worker](int code, QProcess::ExitStatus status) {
        complete(worker, code == 0 && status == QProcess::NormalExit);
    });
    connect(worker, &QProcess::errorOccurred, this, [this, worker](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) complete(worker, false);
    });
    deadline_.start();
    worker->start(scanProgram(), {"--scan"});
}

void ScanService::readOutput(QProcess *worker) {
    while (process_ == worker && !canceled_ && worker->canReadLine()) {
        const auto line = worker->readLine(ScanMessageLimit + 1);
        const auto message = line.size() <= ScanMessageLimit && line.endsWith('\n')
            ? QJsonDocument::fromJson(line).object() : QJsonObject{};
        if (!completed_.isEmpty() || message.isEmpty()) {
            stop("扫描进程返回了无效结果。");
            return;
        }
        deadline_.start();
        if (message["tick"].toBool()) continue;
        if (message["done"].toBool()) {
            completed_ = message;
            continue;
        }
        const auto rows = message["batch"].toArray();
        if (rows.isEmpty() || rows.size() > 64) {
            stop("扫描进程返回了无效批次。");
            return;
        }
        Entries entries;
        entries.reserve(rows.size());
        for (const auto &row : rows) {
            auto entry = entryFromJson(row.toObject());
            if (entry.path.isEmpty()) {
                stop("扫描进程返回了无效素材路径。");
                return;
            }
            entries.append(std::move(entry));
        }
        emit batch(entries);
        if (process_ == worker && !canceled_) emit progress(message["files"].toInt(), message["errors"].toInt());
    }
    if (process_ == worker && !canceled_ && worker->bytesAvailable() >= ScanMessageLimit)
        stop("扫描进程返回的结果超过大小限制。");
}

void ScanService::complete(QProcess *worker, bool success) {
    if (process_ != worker) return;
    readOutput(worker);
    deadline_.stop();
    if (!canceled_ && (!success || completed_.isEmpty() || worker->bytesAvailable() != 0)) {
        canceled_ = true;
        error_ = "目录扫描进程未正常完成，可重试或检查目录。";
    }
    if (!canceled_) {
        auto report = [this](const QJsonValue &value, const QString &status, const QString &message) {
            const auto paths = pathsFrom(value);
            if (canceled_ || paths.isEmpty()) return;
            emit unavailableBatch(paths, status, message);
            for (const auto &path : paths) {
                if (canceled_) break;
                emit unavailable(path, status, message);
            }
        };
        report(completed_["offline"], "offline", "位置不可用或目录无读取权限；已保留索引与收藏");
        report(completed_["missing"], "missing", "文件已移走或删除");
        const auto directories = pathsFrom(completed_["directories"]);
        if (!canceled_ && !directories.isEmpty()) emit unavailableDirectories(directories);
        if (!canceled_) emit progress(completed_["files"].toInt(), completed_["errors"].toInt());
    }
    finish(worker);
}

void ScanService::finish(QProcess *worker) {
    const bool canceled = canceled_;
    const auto error = std::exchange(error_, QString{});
    completed_ = {};
    process_ = nullptr;
    worker->disconnect(this);
    if (worker->state() != QProcess::NotRunning) retiring_.append(worker);
    reapScanProcess(worker);
    if (!error.isEmpty()) emit failed(error);
    emit finished(canceled);
}
}
