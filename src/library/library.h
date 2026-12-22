#pragma once
#include <functional>
#include "asset.h"
#include <QHash>
#include <QObject>
#include <QSet>
#include <QSqlDatabase>

namespace hdr {

// The catalogue: which folders are watched, which files they contain and
// everything the user attached to them (favourites, tags, notes, collections).
// Backed by SQLite; all assets are also kept in memory for instant filtering.
//
// Nothing here touches the image files themselves.
class Library : public QObject {
    Q_OBJECT
public:
    explicit Library(QObject *parent = nullptr);
    ~Library() override;

    // Opens (and creates or upgrades) the database inside `directory`.
    bool open(const QString &directory);
    // False after a failed open(): then nothing can be read or changed.
    bool isOpen() const { return database_.isValid() && database_.isOpen(); }
    // Lets go of the database; nothing can be read or changed afterwards.
    void close();
    QString errorString() const { return error_; }

    // Small named values kept with the catalogue (e.g. the shared-assets folder).
    QString setting(const QString &key) const;
    bool setSetting(const QString &key, const QString &value);

    // Forgets every folder, asset, tag and collection. Settings stay.
    bool clearAll();
    // Writes a complete copy of the database to `file` (which must not exist).
    bool exportTo(const QString &file);

    // --- Folders ---------------------------------------------------------
    QVector<Folder> folders() const { return folders_; }
    // Returns the folder id, or 0 when the path is already covered or invalid.
    qint64 addFolder(const QString &path);
    // Forgets the folder and its assets (including their tags and notes). Files stay on disk.
    bool removeFolder(qint64 folderId);
    // Changes only the upper and lower case of a folder's path (and of that
    // part of its assets' paths). Anything else is refused.
    bool recaseFolder(qint64 folderId, const QString &path);

    // Stores what a finished scan found. When the folder was unreachable
    // nothing is changed except its offline flag. Files that disappeared are
    // deleted from the catalogue unless they carry user data; those are kept
    // and flagged as missing.
    // `unreadable` lists sub-folders the scan could not open; what the
    // catalogue knows inside them is left untouched.
    void applyScan(qint64 folderId, const QVector<ScannedFile> &files, bool reachable,
                   const QStringList &unreadable = {});

    // --- Assets ------------------------------------------------------------
    const QVector<Asset> &assets() const { return assets_; }
    const Asset *asset(qint64 id) const;
    // Stores what was found out about many images, in one go: every write waits
    // for the disk, and thousands of images are read when a folder is added.
    void setImageInfos(const QVector<ImageInfo> &infos);
    void setImageInfo(qint64 id, int width, int height, const QString &format, const QString &error,
                      const QString &colors = {});
    // For tests: the state of a library made before colours were recorded.
    bool forgetColorsForTest();
    // Stores colour signatures (in their text form) for many assets at once.
    // Unknown ids and unreadable signatures are skipped.
    bool setColors(const QVector<QPair<qint64, QString>> &colors);
    // The setters return false when the change could not be saved; nothing
    // has changed then and writeFailed() was emitted.
    bool setFavorite(const QVector<qint64> &ids, bool favorite);
    bool setNote(qint64 id, const QString &note);
    // `when` is milliseconds since 1970; 0 means now.
    bool recordPreview(qint64 id, qint64 when = 0);
    void clearRecent();
    // Removes entries from the catalogue only.
    bool removeAssets(const QVector<qint64> &ids);

    // --- Tags ----------------------------------------------------------------
    QVector<TagCount> tags() const;
    bool addTag(const QVector<qint64> &ids, const QString &tag);
    bool removeTag(const QVector<qint64> &ids, const QString &tag);

    // --- Collections -----------------------------------------------------
    QVector<Collection> collections() const;
    qint64 createCollection(const QString &name);
    void renameCollection(qint64 collectionId, const QString &name);
    void deleteCollection(qint64 collectionId);
    void addToCollection(qint64 collectionId, const QVector<qint64> &ids);
    void removeFromCollection(qint64 collectionId, const QVector<qint64> &ids);
    QSet<qint64> collectionAssets(qint64 collectionId) const;
    QVector<Collection> collectionsOf(qint64 assetId) const;

signals:
    void foldersChanged();
    // The set of assets changed (added, removed, missing flag).
    void assetsReset();
    // Individual assets changed in place.
    void assetsUpdated(const QVector<qint64> &ids);
    void tagsChanged();
    void collectionsChanged();
    // A change could not be saved (database locked, disk full...). Nothing changed.
    void writeFailed(const QString &message);

private:
    bool migrate();
    // Runs `body` in a transaction; commits when it returns true.
    bool write(const std::function<bool()> &body);
    bool run(const QString &sql, const QVariantList &values = {});
    void loadAll();
    Asset *find(qint64 id);
    void rebuildIndex();

    QSqlDatabase database_;
    QString connectionName_;
    QString error_;
    QVector<Folder> folders_;
    QVector<Asset> assets_;
    QHash<qint64, int> indexById_;
};

// Forward slashes, no trailing slash, no "." or ".." parts.
QString normalizedPath(const QString &path);
// The path spelled the way the disk spells it ("d:/hdri" -> "D:/HDRI").
// Parts that do not exist are kept as given.
QString trueCasePath(const QString &path);
// True when `path` is `folder` itself or lies inside it.
bool isInside(const QString &path, const QString &folder);

} // namespace hdr
