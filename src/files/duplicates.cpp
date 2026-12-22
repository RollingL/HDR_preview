#include "duplicates.h"
#include "file_operations.h"
#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <algorithm>

namespace hdr {

namespace {

constexpr qint64 SampleBytes = 256 * 1024;

// Hash of the first and last part of the file. Empty when unreadable.
QByteArray sampleHash(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    QCryptographicHash hash(QCryptographicHash::Sha1);
    hash.addData(file.read(SampleBytes));
    if (file.size() > 2 * SampleBytes) {
        file.seek(file.size() - SampleBytes);
        hash.addData(file.read(SampleBytes));
    }
    return hash.result();
}

} // namespace

DuplicateReport findDuplicates(const QVector<FileEntry> &files, const std::atomic_bool &cancelled,
                               const std::function<void(double)> &progress)
{
    DuplicateReport report;

    // Which part of the bar each step fills. The last one reads whole files.
    constexpr double SizesDone = 0.05;
    constexpr double SamplesDone = 0.25;
    const auto tell = [&](double from, double to, qint64 done, qint64 all) {
        if (progress && all > 0)
            progress(from + (to - from) * double(done) / double(all));
    };

    // 1. Same size (as the file is right now, not as the catalogue remembers it).
    QHash<qint64, QVector<FileEntry>> bySize;
    qsizetype looked = 0;
    for (FileEntry entry : files) {
        if (cancelled.load()) {
            report.cancelled = true;
            return report;
        }
        if (++looked % 100 == 0)
            tell(0, SizesDone, looked, files.size());
        const QFileInfo info(entry.path);
        if (!info.isFile())
            continue;
        entry.size = info.size();
        bySize[entry.size].append(entry);
    }

    // 2. Same beginning and end.
    QVector<QVector<FileEntry>> candidates;
    qint64 totalBytes = 0;
    qsizetype toSample = 0, sampled = 0;
    for (const QVector<FileEntry> &sameSize : std::as_const(bySize))
        toSample += sameSize.size() < 2 ? 0 : sameSize.size();
    for (const QVector<FileEntry> &sameSize : std::as_const(bySize)) {
        if (sameSize.size() < 2)
            continue;
        QHash<QByteArray, QVector<FileEntry>> bySample;
        for (const FileEntry &entry : sameSize) {
            if (cancelled.load()) {
                report.cancelled = true;
                return report;
            }
            const QByteArray key = sampleHash(entry.path);
            if (++sampled % 20 == 0)
                tell(SizesDone, SamplesDone, sampled, toSample);
            if (key.isEmpty())
                report.unreadable.append(entry.path);
            else
                bySample[key].append(entry);
        }
        for (const QVector<FileEntry> &sameSample : std::as_const(bySample)) {
            if (sameSample.size() < 2)
                continue;
            candidates.append(sameSample);
            totalBytes += sameSample.first().size * (sameSample.size() - 1);
        }
    }

    // 3. Byte-by-byte. Each file joins the first cluster whose first member it equals.
    qint64 doneBytes = 0;
    for (const QVector<FileEntry> &candidate : std::as_const(candidates)) {
        QVector<QVector<FileEntry>> clusters;
        for (const FileEntry &entry : candidate) {
            // The same file reached through a second path is not a copy.
            bool alias = false;
            for (const QVector<FileEntry> &cluster : std::as_const(clusters)) {
                for (const FileEntry &member : cluster)
                    alias = alias || sameFile(member.path, entry.path) != SameFile::No;
            }
            if (alias) {
                report.aliases.append(entry.path);
                continue;
            }
            bool placed = false;
            for (QVector<FileEntry> &cluster : clusters) {
                if (filesIdentical(cluster.first().path, entry.path, cancelled)) {
                    cluster.append(entry);
                    placed = true;
                    break;
                }
                if (cancelled.load()) {
                    report.cancelled = true;
                    return report;
                }
            }
            if (!placed)
                clusters.append({entry});
            else
                tell(SamplesDone, 1, doneBytes += entry.size, totalBytes);
        }
        for (const QVector<FileEntry> &cluster : std::as_const(clusters)) {
            if (cluster.size() >= 2)
                report.groups.append({cluster.first().size, cluster});
        }
    }

    for (DuplicateGroup &group : report.groups) {
        std::sort(group.files.begin(), group.files.end(),
                  [](const FileEntry &a, const FileEntry &b) { return a.path < b.path; });
    }
    std::sort(report.groups.begin(), report.groups.end(), [](const DuplicateGroup &a, const DuplicateGroup &b) {
        return a.size != b.size ? a.size > b.size : a.files.first().path < b.files.first().path;
    });
    return report;
}

} // namespace hdr
