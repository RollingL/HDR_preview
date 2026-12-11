#pragma once
#include <QString>
#include <QStringList>
#include <QVector>
#include <atomic>
#include <functional>

namespace hdr {

struct FileEntry {
    qint64 id = 0;
    QString path;
    qint64 size = 0;
};

// Files whose contents are exactly the same, byte for byte.
struct DuplicateGroup {
    qint64 size = 0;
    QVector<FileEntry> files; // two or more
};

struct DuplicateReport {
    QVector<DuplicateGroup> groups; // largest files first
    QStringList unreadable;         // candidates that could not be read
    // Paths left out because they lead to a file that is already listed under
    // another path (or because that could not be ruled out).
    QStringList aliases;
    bool cancelled = false;
};

// Finds identical files. Candidates are narrowed by size, then by a hash of
// the beginning and end of each file, and finally compared byte by byte, so a
// group never rests on a hash alone. `progress` receives values from 0 to 1.
DuplicateReport findDuplicates(const QVector<FileEntry> &files, const std::atomic_bool &cancelled,
                               const std::function<void(double)> &progress = {});

} // namespace hdr
