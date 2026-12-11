#pragma once
#include "color_signature.h"
#include <QMetaType>
#include <QString>
#include <QStringList>
#include <QVector>

namespace hdr {

// One HDR/EXR file known to the library.
struct Asset {
    qint64 id = 0;
    qint64 folderId = 0;
    QString path;        // absolute, forward slashes
    qint64 size = 0;     // bytes
    qint64 modified = 0; // milliseconds since epoch, UTC
    int width = 0;       // 0 until the image has been read once
    int height = 0;
    QString format;      // "hdr" or "exr"
    QString error;       // why the image could not be read, empty when fine
    bool missing = false;
    bool favorite = false;
    QString note;
    QStringList tags;    // sorted
    qint64 added = 0;
    qint64 previewed = 0; // last time it was opened in the preview, 0 = never
    ColorSignature colors; // its dominant colours; empty until its thumbnail was made

    QString name() const { return path.mid(path.lastIndexOf('/') + 1); }
    QString directory() const { return path.left(path.lastIndexOf('/')); }
    bool hasUserData() const { return favorite || !note.isEmpty() || !tags.isEmpty(); }
};

// A file found on disk by the scanner.
struct ScannedFile {
    QString path;
    qint64 size = 0;
    qint64 modified = 0;
};

struct Folder {
    qint64 id = 0;
    QString path;
    bool offline = false; // could not be reached during the last scan
};

struct Collection {
    qint64 id = 0;
    QString name;
    int count = 0;
};

struct TagCount {
    QString name;
    int count = 0;
};

} // namespace hdr

Q_DECLARE_METATYPE(QVector<hdr::ScannedFile>)
