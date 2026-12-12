#pragma once
#include <QLocalServer>
#include <QLockFile>
#include <QObject>
#include <QString>

namespace hdr {

// Makes sure only one window works on a data folder. Every window keeps its
// own copy of the catalogue in memory; two of them writing to one database
// would overwrite each other's notes, favourites and tags. A second start
// hands its request (show the window, open a file) to the first and leaves.
class SingleInstance : public QObject {
    Q_OBJECT
public:
    explicit SingleInstance(const QString &dataDirectory, QObject *parent = nullptr);

    enum class Result {
        Acquired,    // this process owns the data folder now
        Taken,       // another running process owns it
        Unavailable, // the folder cannot be locked at all (drive away, read-only)
    };
    // Waits up to `waitMilliseconds` for an owner that is just closing.
    Result acquire(int waitMilliseconds = 0);

    // Asks the owner to come to the front and, with a path, to open that
    // file. False when it did not answer in time.
    bool notifyOwner(const QString &file, int timeoutMilliseconds = 3000) const;

signals:
    // Another start asked for the window; `file` may be empty.
    void activated(const QString &file);

private:
    void answer();

    QLockFile lock_;
    QString serverName_;
    QLocalServer server_;
};

} // namespace hdr
