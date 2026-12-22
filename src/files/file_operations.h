#pragma once
#include <QString>
#include <atomic>
#include <functional>

// Things the app does to the user's files. Deliberately few and careful:
// nothing here overwrites a file or deletes one permanently.
namespace hdr {

// Whether the path is an ordinary file right now. A folder, a link or a
// junction is never an image of ours, whatever the catalogue remembers about
// the path: moving one to the recycle bin would take everything inside along.
bool isPlainFile(const QString &path);

// What is known about a file that belongs to the library folder `root`.
enum class Presence {
    There,
    Gone,        // the place can be looked at, and the file is not in it
    OutOfReach,  // the drive, the network or a permission is missing
};
Presence presenceOf(const QString &path, const QString &root);

// Moves the file to the system's recycle bin. Never falls back to deleting.
// Refuses anything that is not an ordinary file (see isPlainFile).
bool moveToTrash(const QString &path, QString *error);

// Opens the system file manager with the file selected.
bool revealInFileManager(const QString &path);

// True when both files exist and hold exactly the same bytes.
bool filesIdentical(const QString &a, const QString &b, const std::atomic_bool &cancelled);

// Whether two paths lead to one and the same file on disk (the same folder
// added under two names, a link, a mapped drive next to its network path).
// Such "copies" must never be cleaned up: removing one removes the only file.
enum class SameFile {
    Yes,
    No,
    Unknown, // could not be determined; treat like Yes before deleting anything
};
SameFile sameFile(const QString &a, const QString &b);

// Whether `path` lies in `folder` or below it, judged by what the folders are
// on disk and not by how the paths are spelled (so a link or a second route
// to the folder counts). `stopAt` is where climbing up from `path` ends.
SameFile insideByIdentity(const QString &path, const QString &folder, const QString &stopAt);

enum class CopyOutcome {
    Copied,        // a new file was written
    AlreadyThere,  // an identical file with that name already exists
    Failed,
    Cancelled,
};

struct CopyResult {
    CopyOutcome outcome = CopyOutcome::Failed;
    QString target;  // the resulting (or already present) file
    QString error;
};

// Copies `source` into `directory`. The data goes to a ".part" file first and
// is renamed once complete, so a half-written copy never looks finished. An
// existing different file of the same name is kept; the copy gets " (2)" etc.
// The copy keeps the time the original was last changed. `progress` receives
// how many bytes are done so far.
CopyResult copyInto(const QString &source, const QString &directory, const std::atomic_bool &cancelled,
                    const std::function<void(qint64)> &progress = {});

} // namespace hdr
