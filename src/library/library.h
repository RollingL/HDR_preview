#pragma once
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
    QString errorString() const { return error_; }

    // Small named values kept with the catalogue (e.g. the shared-assets folder).
    QString setting(const QString &key) const;
    void setSetting(const QString &key, const QString &value);

    // --- Folders ---------------------------------------------------------
    QVector<Folder> folders() const { return folders_; }
    // Returns the folder id, or 0 when the path is already covered or invalid.
    qint64 addFolder(const QString &path);
    // Forgets the folder and its assets (including their tags and notes). Files stay on disk.
    void removeFolder(qint64 folderId);

    // Stores what a finished scan found. When the folder was unreachable
    // nothing is changed except its offline flag. Files that disappeared are
    // deleted from the catalogue unless they carry user data; those are kept
    // and flagged as missing.
    void applyScan(qint64 folderId, const QVector<ScannedFile> &files, bool reachable);

    // --- Assets ------------------------------------------------------------
    const QVector<Asset> &assets() const { return assets_; }
    const Asset *asset(qint64 id) const;
    void setImageInfo(qint64 id, int width, int height, const QString &format, const QString &error);
    void setFavorite(const QVector<qint64> &ids, bool favorite);
    void setNote(qint64 id, const QString &note);
    // `when` is milliseconds since 1970; 0 means now.
    void recordPreview(qint64 id, qint64 when = 0);
    void clearRecent();
    // Removes entries from the catalogue only.
    void removeAssets(const QVector<qint64> &ids);

    // --- Tags ----------------------------------------------------------------
    QVector<TagCount> tags() const;
    void addTag(const QVector<qint64> &ids, const QString &tag);
    void removeTag(const QVector<qint64> &ids, const QString &tag);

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

private:
    bool migrate();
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
// True when `path` is `folder` itself or lies inside it.
bool isInside(const QString &path, const QString &folder);

} // namespace hdr
