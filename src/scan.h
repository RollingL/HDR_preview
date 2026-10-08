#pragma once
#include "types.h"
#include <QObject>
#include <QFutureWatcher>
namespace hdr {
class ScanService : public QObject {
    Q_OBJECT
public:
    explicit ScanService(QObject *parent = nullptr);
    ~ScanService();
    bool busy() const { return watcher_.isRunning(); }
    void start(const QStringList &roots, const QStringList &exclusions, const Entries &known);
    void cancel();
signals:
    void batch(const hdr::Entries &entries);
    void unavailable(const QString &path, const QString &status, const QString &error);
    void unavailableBatch(const QStringList &paths, const QString &status, const QString &error);
    // Emitted only for a completed scan; paths are inside its non-excluded scope.
    void unavailableDirectories(const QStringList &directories);
    void progress(int files, int errors);
    void finished(bool canceled);
private:
    QFutureWatcher<void> watcher_;
    Cancel cancel_;
};
}
