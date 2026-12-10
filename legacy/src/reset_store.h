#pragma once
#include <QString>
#include <QStringList>
namespace hdr {
// Caller closes Catalog, decoders and diagnostics before calling off the UI thread.
// Only owned filenames/marked caches are cleared. Partial I/O failure returns false;
// preferences must not be reset then. Path checks cannot defeat concurrent external swaps.
class ResetStore {
public:
    static bool clear(const QString &dataDirectory, const QStringList &cacheRoots, QString *error=nullptr);
};
}
