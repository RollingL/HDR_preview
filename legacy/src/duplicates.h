#pragma once
#include "types.h"
#include <QStringList>
#include <functional>
namespace hdr {
struct DuplicateMember { Entry entry; QString physicalId; bool hardLink = false; };
struct DuplicateGroup { QVector<DuplicateMember> members; QString hash; qint64 reclaimableBytes = 0; };
struct DuplicateIssue { QString path, code, message; };
struct DuplicateScanResult { QVector<DuplicateGroup> groups; QVector<DuplicateIssue> issues; bool cancelled = false; };
using DuplicateProgress = std::function<void(qint64 completed, qint64 total, const QString &path)>;
using DuplicateTrash = std::function<bool(const QString &path, QString *error)>;
struct DuplicateItemResult { QString path; bool success = false; QString error; };
struct DuplicateCleanupResult { QVector<DuplicateItemResult> items; QString error; bool cancelled = false; };
// Synchronous bounded-memory operations. Call from a worker, never the GUI thread.
DuplicateScanResult findDuplicates(const Entries &entries, const Cancel &cancel = {}, const DuplicateProgress &progress = {});
DuplicateCleanupResult verifyAndTrashDuplicateGroup(const DuplicateGroup &group, const QString &keepPath,
    const QStringList &selectedPaths, const Cancel &cancel = {}, const DuplicateTrash &trash = {});
}
