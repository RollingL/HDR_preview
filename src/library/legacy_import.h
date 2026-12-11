#pragma once
#include <QStringList>

// Carries favourites, recent previews and library folders over from HDR Shelf
// 0.5.x. The old files are only read, never changed, so the old version keeps
// working next to the new one.
namespace hdr {

class Library;

struct LegacyData {
    QStringList folders;   // the old version's library folders
    QStringList favorites; // file paths
    QStringList recent;    // file paths, most recently previewed first
    // Old files that exist but could not be read or understood. When this is
    // not empty the import must not be treated as done: it is tried again.
    QStringList problems;

    bool isEmpty() const { return folders.isEmpty() && favorites.isEmpty() && recent.isEmpty(); }
};

// Reads catalog.sqlite, favorites.json and recent-previews.json from a 0.5.x
// data folder. A part that does not exist is simply left empty; one that
// exists but cannot be read is named in `problems`.
LegacyData readLegacyData(const QString &directory);

// Remembers the old favourites and recent previews in the library's settings.
// They cannot be applied right away: the files only become assets once their
// folders have been scanned. The recent previews get their times here, once,
// so their order stays the same however late a folder is scanned, and they
// always sort before anything opened in this version. False when saving failed.
bool storeLegacyMarks(Library &library, const LegacyData &data);

// Applies the remembered marks to the assets that exist by now and keeps the
// rest for a later scan (for example of a network drive that was offline).
// Returns how many assets were marked. Call after each finished scan.
int applyLegacyMarks(Library &library);

} // namespace hdr
