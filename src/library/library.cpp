#include "library.h"
#include <QDateTime>
#include <QDir>
#include <QSqlError>
#include <QSqlQuery>
#include <QUuid>
#include <algorithm>

namespace hdr {

namespace {

constexpr int SchemaVersion = 2;

qint64 now()
{
    return QDateTime::currentMSecsSinceEpoch();
}

// Paths compare without regard to case, as they do on Windows and on a default macOS disk.
bool samePath(const QString &a, const QString &b)
{
    return a.compare(b, Qt::CaseInsensitive) == 0;
}

} // namespace

QString normalizedPath(const QString &path)
{
    QString clean = QDir::cleanPath(QDir::fromNativeSeparators(path));
    while (clean.size() > 1 && clean.endsWith('/') && !clean.endsWith(":/"))
        clean.chop(1);
    return clean;
}

bool isInside(const QString &path, const QString &folder)
{
    if (samePath(path, folder))
        return true;
    const QString prefix = folder.endsWith('/') ? folder : folder + '/';
    return path.startsWith(prefix, Qt::CaseInsensitive);
}

Library::Library(QObject *parent) : QObject(parent) {}

Library::~Library()
{
    if (database_.isValid()) {
        database_.close();
        database_ = {};
        QSqlDatabase::removeDatabase(connectionName_);
    }
}

bool Library::open(const QString &directory)
{
    if (!QDir().mkpath(directory)) {
        error_ = "无法创建数据文件夹：" + directory;
        return false;
    }
    connectionName_ = "library-" + QUuid::createUuid().toString(QUuid::Id128);
    database_ = QSqlDatabase::addDatabase("QSQLITE", connectionName_);
    database_.setDatabaseName(QDir(directory).filePath("library.sqlite"));
    if (!database_.open()) {
        error_ = database_.lastError().text();
        return false;
    }
    run("PRAGMA journal_mode = WAL");
    run("PRAGMA foreign_keys = ON");
    if (!migrate())
        return false;
    loadAll();
    return true;
}

bool Library::run(const QString &sql, const QVariantList &values)
{
    QSqlQuery query(database_);
    query.prepare(sql);
    for (const QVariant &value : values) {
        // A null QString would be stored as SQL NULL; the columns want "".
        const bool nullText = value.typeId() == QMetaType::QString && value.toString().isNull();
        query.addBindValue(nullText ? QVariant(QString("")) : value);
    }
    if (!query.exec()) {
        error_ = query.lastError().text();
        qWarning("Library: %s (%s)", qPrintable(error_), qPrintable(sql));
        return false;
    }
    return true;
}

bool Library::migrate()
{
    QSqlQuery version(database_);
    version.exec("PRAGMA user_version");
    const int current = version.next() ? version.value(0).toInt() : 0;
    if (current > SchemaVersion) {
        error_ = "数据是由更新版本的 HDR Shelf 创建的，请使用新版本打开";
        return false;
    }
    if (current == SchemaVersion)
        return true;

    database_.transaction();
    bool ok = true;
    if (current < 1) {
        ok = run("CREATE TABLE folders (id INTEGER PRIMARY KEY, path TEXT NOT NULL UNIQUE COLLATE NOCASE)")
            && run("CREATE TABLE assets ("
                   " id INTEGER PRIMARY KEY,"
                   " folder_id INTEGER NOT NULL REFERENCES folders(id) ON DELETE CASCADE,"
                   " path TEXT NOT NULL UNIQUE COLLATE NOCASE,"
                   " size INTEGER NOT NULL, modified INTEGER NOT NULL,"
                   " width INTEGER NOT NULL DEFAULT 0, height INTEGER NOT NULL DEFAULT 0,"
                   " format TEXT NOT NULL DEFAULT '', error TEXT NOT NULL DEFAULT '',"
                   " missing INTEGER NOT NULL DEFAULT 0, favorite INTEGER NOT NULL DEFAULT 0,"
                   " note TEXT NOT NULL DEFAULT '', added INTEGER NOT NULL, previewed INTEGER NOT NULL DEFAULT 0)")
            && run("CREATE TABLE tags (id INTEGER PRIMARY KEY, name TEXT NOT NULL UNIQUE COLLATE NOCASE)")
            && run("CREATE TABLE asset_tags ("
                   " asset_id INTEGER NOT NULL REFERENCES assets(id) ON DELETE CASCADE,"
                   " tag_id INTEGER NOT NULL REFERENCES tags(id) ON DELETE CASCADE,"
                   " PRIMARY KEY (asset_id, tag_id))")
            && run("CREATE TABLE collections (id INTEGER PRIMARY KEY, name TEXT NOT NULL UNIQUE COLLATE NOCASE)")
            && run("CREATE TABLE collection_assets ("
                   " collection_id INTEGER NOT NULL REFERENCES collections(id) ON DELETE CASCADE,"
                   " asset_id INTEGER NOT NULL REFERENCES assets(id) ON DELETE CASCADE,"
                   " PRIMARY KEY (collection_id, asset_id))");
    }
    if (ok && current < 2)
        ok = run("CREATE TABLE settings (key TEXT PRIMARY KEY, value TEXT NOT NULL)");
    ok = ok && run(QString("PRAGMA user_version = %1").arg(SchemaVersion));
    if (!ok) {
        database_.rollback();
        return false;
    }
    return database_.commit();
}

void Library::loadAll()
{
    folders_.clear();
    assets_.clear();
    QSqlQuery query(database_);
    query.exec("SELECT id, path FROM folders ORDER BY path");
    while (query.next())
        folders_.append({query.value(0).toLongLong(), query.value(1).toString(), false});

    query.exec("SELECT id, folder_id, path, size, modified, width, height, format, error, missing, favorite,"
               " note, added, previewed FROM assets");
    while (query.next()) {
        Asset asset;
        asset.id = query.value(0).toLongLong();
        asset.folderId = query.value(1).toLongLong();
        asset.path = query.value(2).toString();
        asset.size = query.value(3).toLongLong();
        asset.modified = query.value(4).toLongLong();
        asset.width = query.value(5).toInt();
        asset.height = query.value(6).toInt();
        asset.format = query.value(7).toString();
        asset.error = query.value(8).toString();
        asset.missing = query.value(9).toBool();
        asset.favorite = query.value(10).toBool();
        asset.note = query.value(11).toString();
        asset.added = query.value(12).toLongLong();
        asset.previewed = query.value(13).toLongLong();
        assets_.append(asset);
    }
    rebuildIndex();

    query.exec("SELECT asset_tags.asset_id, tags.name FROM asset_tags JOIN tags ON tags.id = asset_tags.tag_id"
               " ORDER BY tags.name COLLATE NOCASE");
    while (query.next()) {
        if (Asset *asset = find(query.value(0).toLongLong()))
            asset->tags.append(query.value(1).toString());
    }
}

void Library::rebuildIndex()
{
    indexById_.clear();
    indexById_.reserve(assets_.size());
    for (int i = 0; i < assets_.size(); ++i)
        indexById_.insert(assets_[i].id, i);
}

Asset *Library::find(qint64 id)
{
    const auto it = indexById_.constFind(id);
    return it == indexById_.constEnd() ? nullptr : &assets_[*it];
}

const Asset *Library::asset(qint64 id) const
{
    const auto it = indexById_.constFind(id);
    return it == indexById_.constEnd() ? nullptr : &assets_[*it];
}

QString Library::setting(const QString &key) const
{
    QSqlQuery query(database_);
    query.prepare("SELECT value FROM settings WHERE key = ?");
    query.addBindValue(key);
    query.exec();
    return query.next() ? query.value(0).toString() : QString();
}

void Library::setSetting(const QString &key, const QString &value)
{
    run("INSERT INTO settings (key, value) VALUES (?, ?) ON CONFLICT(key) DO UPDATE SET value = excluded.value",
        {key, value});
}

// --- Folders -----------------------------------------------------------------

qint64 Library::addFolder(const QString &path)
{
    const QString clean = normalizedPath(path);
    if (clean.isEmpty())
        return 0;
    for (const Folder &folder : folders_) {
        if (isInside(clean, folder.path))
            return 0; // Already covered by an existing folder.
    }
    // A new parent folder absorbs folders that lie inside it.
    QVector<qint64> absorbed;
    for (const Folder &folder : folders_) {
        if (isInside(folder.path, clean))
            absorbed.append(folder.id);
    }

    database_.transaction();
    QSqlQuery insert(database_);
    insert.prepare("INSERT INTO folders (path) VALUES (?)");
    insert.addBindValue(clean);
    if (!insert.exec()) {
        database_.rollback();
        return 0;
    }
    const qint64 id = insert.lastInsertId().toLongLong();
    for (qint64 old : absorbed) {
        run("UPDATE assets SET folder_id = ? WHERE folder_id = ?", {id, old});
        run("DELETE FROM folders WHERE id = ?", {old});
    }
    database_.commit();

    for (Asset &asset : assets_) {
        if (absorbed.contains(asset.folderId))
            asset.folderId = id;
    }
    folders_.removeIf([&](const Folder &folder) { return absorbed.contains(folder.id); });
    folders_.append({id, clean, false});
    std::sort(folders_.begin(), folders_.end(), [](const Folder &a, const Folder &b) {
        return a.path.compare(b.path, Qt::CaseInsensitive) < 0;
    });
    emit foldersChanged();
    return id;
}

void Library::removeFolder(qint64 folderId)
{
    database_.transaction();
    run("DELETE FROM assets WHERE folder_id = ?", {folderId});
    run("DELETE FROM folders WHERE id = ?", {folderId});
    run("DELETE FROM tags WHERE id NOT IN (SELECT tag_id FROM asset_tags)");
    database_.commit();
    folders_.removeIf([&](const Folder &folder) { return folder.id == folderId; });
    assets_.removeIf([&](const Asset &asset) { return asset.folderId == folderId; });
    rebuildIndex();
    emit foldersChanged();
    emit assetsReset();
    emit tagsChanged();
    emit collectionsChanged();
}

void Library::applyScan(qint64 folderId, const QVector<ScannedFile> &files, bool reachable)
{
    const auto folder = std::find_if(folders_.begin(), folders_.end(),
                                     [&](const Folder &f) { return f.id == folderId; });
    if (folder == folders_.end())
        return; // Removed while the scan was running.
    if (folder->offline == reachable) {
        folder->offline = !reachable;
        emit foldersChanged();
    }
    if (!reachable)
        return;

    QHash<QString, int> known; // lower-case path -> index in assets_
    for (int i = 0; i < assets_.size(); ++i) {
        if (assets_[i].folderId == folderId)
            known.insert(assets_[i].path.toLower(), i);
    }

    bool changedSet = false;
    QVector<qint64> updated;
    QVector<qint64> removed;
    database_.transaction();
    QSqlQuery insert(database_);
    insert.prepare("INSERT INTO assets (folder_id, path, size, modified, added) VALUES (?, ?, ?, ?, ?)");
    QSqlQuery update(database_);
    update.prepare("UPDATE assets SET path = ?, size = ?, modified = ?, width = 0, height = 0, format = '',"
                   " error = '', missing = 0 WHERE id = ?");
    QSqlQuery found(database_);
    found.prepare("UPDATE assets SET missing = 0 WHERE id = ?");

    const qint64 timestamp = now();
    for (const ScannedFile &file : files) {
        const QString key = file.path.toLower();
        const auto it = known.constFind(key);
        if (it == known.constEnd()) {
            insert.addBindValue(folderId);
            insert.addBindValue(file.path);
            insert.addBindValue(file.size);
            insert.addBindValue(file.modified);
            insert.addBindValue(timestamp);
            if (!insert.exec())
                continue;
            Asset asset;
            asset.id = insert.lastInsertId().toLongLong();
            asset.folderId = folderId;
            asset.path = file.path;
            asset.size = file.size;
            asset.modified = file.modified;
            asset.added = timestamp;
            assets_.append(asset);
            changedSet = true;
            continue;
        }
        Asset &asset = assets_[*it];
        known.remove(key);
        if (asset.size != file.size || asset.modified != file.modified) {
            // The file was replaced: its picture has to be read again.
            update.addBindValue(file.path);
            update.addBindValue(file.size);
            update.addBindValue(file.modified);
            update.addBindValue(asset.id);
            update.exec();
            asset.path = file.path;
            asset.size = file.size;
            asset.modified = file.modified;
            asset.width = asset.height = 0;
            asset.format.clear();
            asset.error.clear();
            asset.missing = false;
            updated.append(asset.id);
        } else if (asset.missing) {
            found.addBindValue(asset.id);
            found.exec();
            asset.missing = false;
            changedSet = true;
        }
    }

    // Whatever is left in `known` is no longer on disk.
    for (const int index : std::as_const(known)) {
        Asset &asset = assets_[index];
        QSqlQuery membership(database_);
        membership.prepare("SELECT 1 FROM collection_assets WHERE asset_id = ? LIMIT 1");
        membership.addBindValue(asset.id);
        membership.exec();
        const bool keep = asset.hasUserData() || membership.next();
        if (keep) {
            if (!asset.missing) {
                run("UPDATE assets SET missing = 1 WHERE id = ?", {asset.id});
                asset.missing = true;
                changedSet = true;
            }
        } else {
            run("DELETE FROM assets WHERE id = ?", {asset.id});
            removed.append(asset.id);
        }
    }
    database_.commit();

    if (!removed.isEmpty()) {
        assets_.removeIf([&](const Asset &asset) { return removed.contains(asset.id); });
        changedSet = true;
    }
    if (changedSet) {
        rebuildIndex();
        emit assetsReset();
    }
    if (!updated.isEmpty())
        emit assetsUpdated(updated);
}

// --- Assets --------------------------------------------------------------------

void Library::setImageInfo(qint64 id, int width, int height, const QString &format, const QString &error)
{
    Asset *asset = find(id);
    if (!asset)
        return;
    run("UPDATE assets SET width = ?, height = ?, format = ?, error = ? WHERE id = ?",
        {width, height, format, error, id});
    asset->width = width;
    asset->height = height;
    asset->format = format;
    asset->error = error;
    emit assetsUpdated({id});
}

void Library::setFavorite(const QVector<qint64> &ids, bool favorite)
{
    QVector<qint64> changed;
    database_.transaction();
    for (qint64 id : ids) {
        Asset *asset = find(id);
        if (!asset || asset->favorite == favorite)
            continue;
        run("UPDATE assets SET favorite = ? WHERE id = ?", {favorite, id});
        asset->favorite = favorite;
        changed.append(id);
    }
    database_.commit();
    if (!changed.isEmpty())
        emit assetsUpdated(changed);
}

void Library::setNote(qint64 id, const QString &note)
{
    Asset *asset = find(id);
    if (!asset || asset->note == note)
        return;
    run("UPDATE assets SET note = ? WHERE id = ?", {note, id});
    asset->note = note;
    emit assetsUpdated({id});
}

void Library::recordPreview(qint64 id, qint64 when)
{
    Asset *asset = find(id);
    if (!asset)
        return;
    asset->previewed = when > 0 ? when : now();
    run("UPDATE assets SET previewed = ? WHERE id = ?", {asset->previewed, id});
    emit assetsUpdated({id});
}

void Library::clearRecent()
{
    run("UPDATE assets SET previewed = 0");
    QVector<qint64> changed;
    for (Asset &asset : assets_) {
        if (asset.previewed != 0) {
            asset.previewed = 0;
            changed.append(asset.id);
        }
    }
    if (!changed.isEmpty())
        emit assetsUpdated(changed);
}

void Library::removeAssets(const QVector<qint64> &ids)
{
    if (ids.isEmpty())
        return;
    database_.transaction();
    for (qint64 id : ids)
        run("DELETE FROM assets WHERE id = ?", {id});
    run("DELETE FROM tags WHERE id NOT IN (SELECT tag_id FROM asset_tags)");
    database_.commit();
    assets_.removeIf([&](const Asset &asset) { return ids.contains(asset.id); });
    rebuildIndex();
    emit assetsReset();
    emit tagsChanged();
    emit collectionsChanged();
}

// --- Tags ------------------------------------------------------------------------

QVector<TagCount> Library::tags() const
{
    QVector<TagCount> result;
    QSqlQuery query(database_);
    query.exec("SELECT tags.name, COUNT(asset_tags.asset_id) FROM tags"
               " JOIN asset_tags ON asset_tags.tag_id = tags.id GROUP BY tags.id ORDER BY tags.name COLLATE NOCASE");
    while (query.next())
        result.append({query.value(0).toString(), query.value(1).toInt()});
    return result;
}

void Library::addTag(const QVector<qint64> &ids, const QString &tag)
{
    const QString name = tag.simplified();
    if (name.isEmpty() || ids.isEmpty())
        return;
    database_.transaction();
    run("INSERT OR IGNORE INTO tags (name) VALUES (?)", {name});
    QSqlQuery lookup(database_);
    lookup.prepare("SELECT id, name FROM tags WHERE name = ?");
    lookup.addBindValue(name);
    lookup.exec();
    if (!lookup.next()) {
        database_.rollback();
        return;
    }
    const qint64 tagId = lookup.value(0).toLongLong();
    const QString stored = lookup.value(1).toString(); // keeps the spelling used first
    QVector<qint64> changed;
    for (qint64 id : ids) {
        Asset *asset = find(id);
        if (!asset || asset->tags.contains(stored, Qt::CaseInsensitive))
            continue;
        run("INSERT OR IGNORE INTO asset_tags (asset_id, tag_id) VALUES (?, ?)", {id, tagId});
        asset->tags.append(stored);
        asset->tags.sort(Qt::CaseInsensitive);
        changed.append(id);
    }
    database_.commit();
    if (!changed.isEmpty()) {
        emit assetsUpdated(changed);
        emit tagsChanged();
    }
}

void Library::removeTag(const QVector<qint64> &ids, const QString &tag)
{
    QVector<qint64> changed;
    database_.transaction();
    for (qint64 id : ids) {
        Asset *asset = find(id);
        if (!asset)
            continue;
        const qsizetype index = asset->tags.indexOf(tag, 0, Qt::CaseInsensitive);
        if (index < 0)
            continue;
        run("DELETE FROM asset_tags WHERE asset_id = ? AND tag_id = (SELECT id FROM tags WHERE name = ?)", {id, tag});
        asset->tags.removeAt(index);
        changed.append(id);
    }
    run("DELETE FROM tags WHERE id NOT IN (SELECT tag_id FROM asset_tags)");
    database_.commit();
    if (!changed.isEmpty()) {
        emit assetsUpdated(changed);
        emit tagsChanged();
    }
}

// --- Collections -------------------------------------------------------------------

QVector<Collection> Library::collections() const
{
    QVector<Collection> result;
    QSqlQuery query(database_);
    query.exec("SELECT collections.id, collections.name, COUNT(collection_assets.asset_id) FROM collections"
               " LEFT JOIN collection_assets ON collection_assets.collection_id = collections.id"
               " GROUP BY collections.id ORDER BY collections.name COLLATE NOCASE");
    while (query.next())
        result.append({query.value(0).toLongLong(), query.value(1).toString(), query.value(2).toInt()});
    return result;
}

qint64 Library::createCollection(const QString &name)
{
    const QString clean = name.simplified();
    if (clean.isEmpty())
        return 0;
    QSqlQuery insert(database_);
    insert.prepare("INSERT INTO collections (name) VALUES (?)");
    insert.addBindValue(clean);
    if (!insert.exec())
        return 0; // The name is taken.
    emit collectionsChanged();
    return insert.lastInsertId().toLongLong();
}

void Library::renameCollection(qint64 collectionId, const QString &name)
{
    const QString clean = name.simplified();
    if (clean.isEmpty())
        return;
    QSqlQuery update(database_);
    update.prepare("UPDATE collections SET name = ? WHERE id = ?");
    update.addBindValue(clean);
    update.addBindValue(collectionId);
    if (update.exec())
        emit collectionsChanged();
}

void Library::deleteCollection(qint64 collectionId)
{
    run("DELETE FROM collections WHERE id = ?", {collectionId});
    emit collectionsChanged();
}

void Library::addToCollection(qint64 collectionId, const QVector<qint64> &ids)
{
    database_.transaction();
    for (qint64 id : ids)
        run("INSERT OR IGNORE INTO collection_assets (collection_id, asset_id) VALUES (?, ?)", {collectionId, id});
    database_.commit();
    emit collectionsChanged();
}

void Library::removeFromCollection(qint64 collectionId, const QVector<qint64> &ids)
{
    database_.transaction();
    for (qint64 id : ids)
        run("DELETE FROM collection_assets WHERE collection_id = ? AND asset_id = ?", {collectionId, id});
    database_.commit();
    emit collectionsChanged();
}

QSet<qint64> Library::collectionAssets(qint64 collectionId) const
{
    QSet<qint64> ids;
    QSqlQuery query(database_);
    query.prepare("SELECT asset_id FROM collection_assets WHERE collection_id = ?");
    query.addBindValue(collectionId);
    query.exec();
    while (query.next())
        ids.insert(query.value(0).toLongLong());
    return ids;
}

QVector<Collection> Library::collectionsOf(qint64 assetId) const
{
    QVector<Collection> result;
    QSqlQuery query(database_);
    query.prepare("SELECT collections.id, collections.name FROM collections"
                  " JOIN collection_assets ON collection_assets.collection_id = collections.id"
                  " WHERE collection_assets.asset_id = ? ORDER BY collections.name COLLATE NOCASE");
    query.addBindValue(assetId);
    query.exec();
    while (query.next())
        result.append({query.value(0).toLongLong(), query.value(1).toString(), 0});
    return result;
}

} // namespace hdr
