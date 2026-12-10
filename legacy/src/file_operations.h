#pragma once
#include "types.h"
#include <QUrl>
#include <functional>
namespace hdr {
struct FileOperationResult {
    QString path, displayPath, code, error;
    bool success=false;
    QString remainingTemporaryPath{};
};
using FileOperationResults=QVector<FileOperationResult>;
using TrashFunction=std::function<bool(const QString &,QString *)>;
// Run on a worker thread. Never falls back to permanent deletion.
// After explicit user confirmation, missing/offline/unreadable sources return
// success/code "unavailable" without invoking trash; the caller may then remove
// application records and caches. Available sources still require version checks.
FileOperationResults trashFiles(const Entries &entries,const Cancel &cancel={},const TrashFunction &trash={});
// Copies into an existing shared directory on a worker thread.
FileOperationResults copyToSharedAssets(const Entries &entries, const QString &directory, const Cancel &cancel = {});
QList<QUrl> fileUrls(const Entries &entries);
QString filePathsText(const Entries &entries);
// Run on a worker thread: Windows Shell path parsing can block on remote locations.
bool revealFile(const QString &path);
}
