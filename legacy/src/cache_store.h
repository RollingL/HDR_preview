#pragma once
#include "types.h"

namespace hdr {
// Only the dedicated, marked subdirectory is managed. The caller must stop all
// cache users before clear(), and run that potentially lengthy operation off UI.
// Cache roots/structural children and legacy roots reject symbolic links and
// junctions; interrupted jobs reject junctions without traversing their targets.
// These path-based checks do not protect against concurrent external path swaps.
class CacheStore {
public:
    static QString rootFor(const QString &dataDirectory);
    static QString thumbnails(const QString &root);
    static QString work(const QString &root);
    static bool prepare(const QString &root, QString *error=nullptr);
    static bool migrateLegacy(const QString &dataDirectory, const QString &root, QString *error=nullptr);
    // Run off UI: trim hash PNGs and reclaim tracked jobs after both process locks are free.
    static bool trim(const QString &root, qint64 limit, QString *error=nullptr);
    // Remove one 64-hex cache key without creating directories. Run off UI.
    static bool removeThumbnail(const QString &root, const QString &key, QString *error=nullptr);
    static bool clear(const QString &root, QString *error=nullptr);
};

// The metadata and pixels share the same versioned cache key and atomic write.
bool readCachedThumbnailMetadata(const QString &directory, Entry &entry);
bool writeCachedThumbnail(const QString &path, QImage image, const QJsonObject &metadata, QString *error);
}
