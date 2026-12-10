#pragma once
#include <QImage>
#include <QString>

namespace hdr {

struct SourceInfo;
struct ReadError;

inline constexpr char ThumbnailWorkerSwitch[] = "--thumbnail-worker";
inline constexpr int ThumbnailWidth = 512;

// Decodes `path` into a small tone-mapped picture (auto exposure, Reinhard).
bool makeThumbnail(const QString &path, int maximumWidth, int threads, QImage *thumbnail, SourceInfo *info,
                   ReadError *error);

// Entry point of a thumbnail worker process. It stays alive and handles one
// job per line of JSON on stdin:
//   service -> {"id":..,"path":..,"output":..}
//   worker  -> {"id":..,"ok":true,"width":..,"height":..,"format":..}
//           or {"id":..,"ok":false,"code":..,"message":..}
// It exits when stdin closes.
int runThumbnailWorker();

} // namespace hdr
