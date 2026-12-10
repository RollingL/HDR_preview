#pragma once
#include "types.h"
#include <QObject>
#include <QPointer>
#include <QProcess>
#include <QTimer>

namespace hdr {
int runScanWorker();

class ScanService : public QObject {
    Q_OBJECT
public:
    explicit ScanService(QObject *parent = nullptr);
    ~ScanService() override;
    // The app uses its current executable. Tests can use the sibling HDRShelf binary.
    static void setWorkerExecutable(const QString &path);
    void setWorkerTimeout(int milliseconds);
    bool busy() const { return process_ != nullptr; }
    void start(const QStringList &roots, const QStringList &exclusions, const Entries &known,
               const QString &thumbnailCacheDirectory = {});
    void cancel();
signals:
    void batch(const hdr::Entries &entries);
    void unavailable(const QString &path, const QString &status, const QString &error);
    void unavailableBatch(const QStringList &paths, const QString &status, const QString &error);
    // Emitted only for a completed scan; paths are inside its non-excluded scope.
    void unavailableDirectories(const QStringList &directories);
    void progress(int files, int errors);
    void failed(const QString &message);
    void finished(bool canceled);
private:
    void readOutput(QProcess *worker);
    void complete(QProcess *worker, bool success);
    void finish(QProcess *worker);
    void stop(const QString &error = {});
    QProcess *process_ = nullptr;
    QList<QPointer<QProcess>> retiring_;
    QTimer deadline_;
    QJsonObject completed_;
    QString error_;
    bool canceled_ = false;
};
}
