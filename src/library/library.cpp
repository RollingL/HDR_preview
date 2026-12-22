#include "library.h"
#include <QDateTime>
#include <QDir>
#include <QSqlError>
#include <QSqlQuery>
#include <QUuid>
#include <QSet>
#include <algorithm>

namespace hdr {

namespace {

constexpr int SchemaVersion = 3;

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

QString trueCasePath(const QString &path)
{
    const QString clean = normalizedPath(path);
    const QStringList parts = clean.split('/');
    QString built;
    qsizetype next = 0;
    if (clean.startsWith("//")) {
        // "//server/share": the names of the server and the share stay as typed.
        if (parts.size() < 4)
            return clean;
        built = "//" + parts[2] + '/' + parts[3];
        next = 4;
    } else if (parts.first().size() == 2 && parts.first().at(1) == ':') {
        built = parts.first().toUpper();
        next = 1;
    } else if (clean.startsWith('/')) {
        next = 1;
    } else {
        return clean;
    }
    for (; next < parts.size(); ++next) {
        const QString &name = parts[next];
        if (name.isEmpty())
            continue;
        const QStringList entries = QDir(built + '/').entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);
        QString spelled;
        for (const QString &entry : entries) {
            if (entry == name) {
                spelled = entry;
                break;
            }
            if (spelled.isEmpty() && entry.compare(name, Qt::CaseInsensitive) == 0)
                spelled = entry;
        }
        built += '/' + (spelled.isEmpty() ? name : spelled);
    }
    return normalizedPath(built.endsWith(':') ? built + '/' : built);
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
    close();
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
    // A database another program holds locked should fail a write soon, not
    // freeze the window for seconds.
    database_.setConnectOptions("QSQLITE_BUSY_TIMEOUT=1500");
    if (!database_.open()) {
        error_ = database_.lastError().text();
        close();
        return false;
    }
    run("PRAGMA journal_mode = WAL");
    run("PRAGMA foreign_keys = ON");
    // One transaction can cover thousands of new thumbnails; without this the
    // log that takes would keep its size on the disk for good.
    run("PRAGMA journal_size_limit = 4194304");
    if (!migrate()) {
        // Never leave a connection that could write to data this version does
        // not understand.
        const QString reason = error_;
        close();
        error_ = reason;
        return false;
    }
    // Removing an asset looks for its collections and tags. Without these every
    // removal reads both tables from start to end.
    run("CREATE INDEX IF NOT EXISTS collection_assets_by_asset ON collection_assets (asset_id)");
    run("CREATE INDEX IF NOT EXISTS asset_tags_by_tag ON asset_tags (tag_id)");
    loadAll();
    return true;
}

void Library::close()
{
    if (!database_.isValid())
        return;
    database_.close();
    database_ = {};
    QSqlDatabase::removeDatabase(connectionName_);
    folders_.clear();
    assets_.clear();
    indexById_.clear();
}

bool Library::write(const std::function<bool()> &body)
{
    if (!isOpen())
        return false;
    bool ok = database_.transaction();
    if (!ok)
        error_ = database_.lastError().text();
    ok = ok && body();
    if (ok && !database_.commit()) {
        error_ = database_.lastError().text();
        ok = false;
    }
    if (!ok) {
        database_.rollback();
        emit writeFailed(error_);
    }
    return ok;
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
    // 3: the dominant colours of each picture, for ordering by colour.
    if (ok && current < 3)
        ok = run("ALTER TABLE assets ADD COLUMN colors TEXT NOT NULL DEFAULT ''");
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
               " note, added, previewed, colors FROM assets");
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
        asset.colors = decodeSignature(query.value(14).toString());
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
    if (!isOpen())
        return {};
    QSqlQuery query(database_);
    query.prepare("SELECT value FROM settings WHERE key = ?");
    query.addBindValue(key);
    query.exec();
    return query.next() ? query.value(0).toString() : QString();
}

bool Library::setSetting(const QString &key, const QString &value)
{
    return write([&] {
        return run("INSERT INTO settings (key, value) VALUES (?, ?) ON CONFLICT(key) DO UPDATE SET value = excluded.value",
                   {key, value});
    });
}

// --- Folders -----------------------------------------------------------------
//
// Every change below is written to the database first, in one transaction, and
// only then applied to the copies in memory. When the write fails nothing
// changes and writeFailed() is emitted, so the window never shows something
// that is not saved.

qint64 Library::addFolder(const QString &path)
{
    const QString clean = normalizedPath(path);
    if (clean.isEmpty() || !isOpen())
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

    qint64 id = 0;
    const bool saved = write([&] {
        QSqlQuery insert(database_);
        insert.prepare("INSERT INTO folders (path) VALUES (?)");
        insert.addBindValue(clean);
        if (!insert.exec()) {
            error_ = insert.lastError().text();
            return false;
        }
        id = insert.lastInsertId().toLongLong();
        for (qint64 old : absorbed) {
            if (!run("UPDATE assets SET folder_id = ? WHERE folder_id = ?", {id, old})
                || !run("DELETE FROM folders WHERE id = ?", {old}))
                return false;
        }
        return true;
    });
    if (!saved)
        return 0;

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

bool Library::removeFolder(qint64 folderId)
{
    const bool saved = write([&] {
        return run("DELETE FROM assets WHERE folder_id = ?", {folderId})
            && run("DELETE FROM folders WHERE id = ?", {folderId})
            && run("DELETE FROM tags WHERE id NOT IN (SELECT tag_id FROM asset_tags)");
    });
    if (!saved)
        return false;
    folders_.removeIf([&](const Folder &folder) { return folder.id == folderId; });
    assets_.removeIf([&](const Asset &asset) { return asset.folderId == folderId; });
    rebuildIndex();
    emit foldersChanged();
    emit assetsReset();
    emit tagsChanged();
    emit collectionsChanged();
    return true;
}

bool Library::recaseFolder(qint64 folderId, const QString &path)
{
    const auto folder = std::find_if(folders_.begin(), folders_.end(), [&](const Folder &f) { return f.id == folderId; });
    if (folder == folders_.end() || folder->path == path || folder->path.compare(path, Qt::CaseInsensitive) != 0)
        return false;
    const QString old = folder->path;
    const bool saved = write([&] {
        return run("UPDATE folders SET path = ? WHERE id = ?", {path, folderId})
            // Qt counts UTF-16 units, SQLite counts characters; an emoji in the
            // folder name makes the two differ. So SQLite measures the old
            // path itself.
            && run("UPDATE assets SET path = ? || substr(path, length(?) + 1) WHERE folder_id = ? AND length(path) >= length(?)",
                   {path, old, folderId, old});
    });
    if (!saved)
        return false;
    folder->path = path;
    QVector<qint64> changed;
    for (Asset &asset : assets_) {
        if (asset.folderId == folderId && asset.path.startsWith(old, Qt::CaseInsensitive)) {
            asset.path = path + asset.path.mid(old.size());
            changed.append(asset.id);
        }
    }
    emit foldersChanged();
    if (!changed.isEmpty())
        emit assetsUpdated(changed);
    return true;
}

void Library::applyScan(qint64 folderId, const QVector<ScannedFile> &files, bool reachable,
                        const QStringList &unreadable)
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

    // What the scan means, worked out before anything is written.
    struct Replaced {
        int index;
        ScannedFile file;
    };
    QVector<ScannedFile> added;
    QVector<Replaced> replaced;
    QVector<int> foundAgain;
    QVector<int> nowMissing;
    QSet<qint64> removed;
    for (const ScannedFile &file : files) {
        const QString key = file.path.toLower();
        const auto it = known.constFind(key);
        if (it == known.constEnd()) {
            added.append(file);
            continue;
        }
        const Asset &asset = assets_[*it];
        if (asset.size != file.size || asset.modified != file.modified)
            replaced.append({*it, file}); // Its picture has to be read again.
        else if (asset.missing)
            foundAgain.append(*it);
        known.remove(key);
    }
    // Whatever is left in `known` was not seen. Inside a sub-folder the scan
    // could not open that says nothing: those entries stay exactly as they are.
    QSet<qint64> inCollections;
    {
        QSqlQuery membership(database_);
        membership.exec("SELECT DISTINCT asset_id FROM collection_assets");
        while (membership.next())
            inCollections.insert(membership.value(0).toLongLong());
    }
    for (const int index : std::as_const(known)) {
        const Asset &asset = assets_[index];
        const bool hidden = std::any_of(unreadable.begin(), unreadable.end(),
                                        [&](const QString &directory) { return isInside(asset.path, directory); });
        if (hidden)
            continue;
        if (asset.hasUserData() || inCollections.contains(asset.id)) {
            if (!asset.missing)
                nowMissing.append(index);
        } else {
            removed.insert(asset.id);
        }
    }
    if (added.isEmpty() && replaced.isEmpty() && foundAgain.isEmpty() && nowMissing.isEmpty() && removed.isEmpty())
        return;

    const qint64 timestamp = now();
    QVector<qint64> addedIds;
    const bool saved = write([&] {
        QSqlQuery insert(database_);
        insert.prepare("INSERT INTO assets (folder_id, path, size, modified, added) VALUES (?, ?, ?, ?, ?)");
        for (const ScannedFile &file : std::as_const(added)) {
            insert.addBindValue(folderId);
            insert.addBindValue(file.path);
            insert.addBindValue(file.size);
            insert.addBindValue(file.modified);
            insert.addBindValue(timestamp);
            if (!insert.exec()) {
                error_ = insert.lastError().text();
                return false;
            }
            addedIds.append(insert.lastInsertId().toLongLong());
        }
        for (const Replaced &entry : std::as_const(replaced)) {
            if (!run("UPDATE assets SET path = ?, size = ?, modified = ?, width = 0, height = 0, format = '',"
                     " error = '', missing = 0, colors = '' WHERE id = ?",
                     {entry.file.path, entry.file.size, entry.file.modified, assets_[entry.index].id}))
                return false;
        }
        for (const int index : std::as_const(foundAgain)) {
            if (!run("UPDATE assets SET missing = 0 WHERE id = ?", {assets_[index].id}))
                return false;
        }
        for (const int index : std::as_const(nowMissing)) {
            if (!run("UPDATE assets SET missing = 1 WHERE id = ?", {assets_[index].id}))
                return false;
        }
        for (const qint64 id : std::as_const(removed)) {
            if (!run("DELETE FROM assets WHERE id = ?", {id}))
                return false;
        }
        return true;
    });
    if (!saved)
        return;

    QVector<qint64> updated;
    for (const Replaced &entry : std::as_const(replaced)) {
        Asset &asset = assets_[entry.index];
        asset.path = entry.file.path;
        asset.size = entry.file.size;
        asset.modified = entry.file.modified;
        asset.width = asset.height = 0;
        asset.format.clear();
        asset.error.clear();
        asset.retry = false;
        asset.colors.clear();
        asset.missing = false;
        updated.append(asset.id);
    }
    for (const int index : std::as_const(foundAgain)) {
        assets_[index].missing = false;
        updated.append(assets_[index].id);
    }
    for (const int index : std::as_const(nowMissing)) {
        assets_[index].missing = true;
        updated.append(assets_[index].id);
    }
    for (qsizetype i = 0; i < added.size(); ++i) {
        Asset asset;
        asset.id = addedIds[i];
        asset.folderId = folderId;
        asset.path = added[i].path;
        asset.size = added[i].size;
        asset.modified = added[i].modified;
        asset.added = timestamp;
        assets_.append(asset);
    }
    if (!removed.isEmpty())
        assets_.removeIf([&](const Asset &asset) { return removed.contains(asset.id); });
    if (!added.isEmpty() || !removed.isEmpty()) {
        rebuildIndex();
        emit assetsReset();
    }
    // Also for assets that only became missing or came back: they keep their
    // place in the list, so nothing else would tell the views.
    if (!updated.isEmpty())
        emit assetsUpdated(updated);
}

// --- Assets --------------------------------------------------------------------

void Library::setImageInfo(qint64 id, int width, int height, const QString &format, const QString &error,
                           const QString &colors)
{
    setImageInfos({{id, width, height, format, error, colors}});
}

void Library::setImageInfos(const QVector<ImageInfo> &infos)
{
    QVector<ImageInfo> known;
    for (const ImageInfo &info : infos) {
        if (find(info.assetId))
            known.append(info);
    }
    if (known.isEmpty())
        return;
    const bool saved = write([&] {
        for (const ImageInfo &info : std::as_const(known)) {
            const QString error = info.temporary ? QString() : info.error;
            if (!run("UPDATE assets SET width = ?, height = ?, format = ?, error = ? WHERE id = ?",
                     {info.width, info.height, info.format, error, info.assetId}))
                return false;
            if (!decodeSignature(info.colors).isEmpty()
                && !run("UPDATE assets SET colors = ? WHERE id = ?", {info.colors, info.assetId}))
                return false;
        }
        return true;
    });
    if (!saved)
        return;
    QVector<qint64> changed;
    for (const ImageInfo &info : std::as_const(known)) {
        Asset *asset = find(info.assetId);
        if (const ColorSignature signature = decodeSignature(info.colors); !signature.isEmpty())
            asset->colors = signature;
        asset->width = info.width;
        asset->height = info.height;
        asset->format = info.format;
        asset->error = info.error;
        asset->retry = info.temporary;
        changed.append(info.assetId);
    }
    emit assetsUpdated(changed);
}

bool Library::forgetColorsForTest()
{
    const bool saved = write([&] { return run("UPDATE assets SET colors = ''"); });
    if (saved) {
        for (Asset &asset : assets_)
            asset.colors.clear();
    }
    return saved;
}

bool Library::setColors(const QVector<QPair<qint64, QString>> &colors)
{
    QVector<QPair<qint64, QString>> usable;
    for (const auto &entry : colors) {
        if (find(entry.first) && !decodeSignature(entry.second).isEmpty())
            usable.append(entry);
    }
    if (usable.isEmpty())
        return true;
    const bool saved = write([&] {
        for (const auto &[id, text] : std::as_const(usable)) {
            if (!run("UPDATE assets SET colors = ? WHERE id = ?", {text, id}))
                return false;
        }
        return true;
    });
    if (!saved)
        return false;
    QVector<qint64> changed;
    for (const auto &[id, text] : std::as_const(usable)) {
        find(id)->colors = decodeSignature(text);
        changed.append(id);
    }
    emit assetsUpdated(changed);
    return true;
}

bool Library::setFavorite(const QVector<qint64> &ids, bool favorite)
{
    QVector<qint64> changed;
    for (qint64 id : ids) {
        const Asset *asset = find(id);
        if (asset && asset->favorite != favorite)
            changed.append(id);
    }
    if (changed.isEmpty())
        return true;
    const bool saved = write([&] {
        for (qint64 id : std::as_const(changed)) {
            if (!run("UPDATE assets SET favorite = ? WHERE id = ?", {favorite, id}))
                return false;
        }
        return true;
    });
    if (!saved)
        return false;
    for (qint64 id : std::as_const(changed))
        find(id)->favorite = favorite;
    emit assetsUpdated(changed);
    return true;
}

bool Library::setNote(qint64 id, const QString &note)
{
    Asset *asset = find(id);
    if (!asset)
        return false;
    if (asset->note == note)
        return true;
    if (!write([&] { return run("UPDATE assets SET note = ? WHERE id = ?", {note, id}); }))
        return false;
    asset->note = note;
    emit assetsUpdated({id});
    return true;
}

bool Library::recordPreview(qint64 id, qint64 when)
{
    Asset *asset = find(id);
    if (!asset)
        return false;
    const qint64 time = when > 0 ? when : now();
    if (!write([&] { return run("UPDATE assets SET previewed = ? WHERE id = ?", {time, id}); }))
        return false;
    asset->previewed = time;
    emit assetsUpdated({id});
    return true;
}

bool Library::clearAll()
{
    const bool saved = write([&] {
        return run("DELETE FROM collection_assets") && run("DELETE FROM asset_tags") && run("DELETE FROM collections")
            && run("DELETE FROM tags") && run("DELETE FROM assets") && run("DELETE FROM folders");
    });
    if (!saved)
        return false;
    folders_.clear();
    assets_.clear();
    rebuildIndex();
    emit foldersChanged();
    emit assetsReset();
    emit tagsChanged();
    emit collectionsChanged();
    return true;
}

bool Library::exportTo(const QString &file)
{
    if (!isOpen())
        return false;
    // VACUUM INTO gives one complete file, including what still sits in the
    // write-ahead log. It cannot run inside a transaction.
    QSqlQuery query(database_);
    query.prepare("VACUUM INTO ?");
    query.addBindValue(file);
    if (query.exec())
        return true;
    error_ = query.lastError().text();
    return false;
}

void Library::clearRecent()
{
    if (!write([&] { return run("UPDATE assets SET previewed = 0"); }))
        return;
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

bool Library::removeAssets(const QVector<qint64> &ids)
{
    const QSet<qint64> gone(ids.begin(), ids.end());
    if (ids.isEmpty())
        return true;
    const bool saved = write([&] {
        for (qint64 id : ids) {
            if (!run("DELETE FROM assets WHERE id = ?", {id}))
                return false;
        }
        return run("DELETE FROM tags WHERE id NOT IN (SELECT tag_id FROM asset_tags)");
    });
    if (!saved)
        return false;
    assets_.removeIf([&](const Asset &asset) { return gone.contains(asset.id); });
    rebuildIndex();
    emit assetsReset();
    emit tagsChanged();
    emit collectionsChanged();
    return true;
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

bool Library::addTag(const QVector<qint64> &ids, const QString &tag)
{
    const QString name = tag.simplified();
    if (name.isEmpty() || ids.isEmpty())
        return true;
    QString stored; // keeps the spelling used first
    QVector<qint64> changed;
    const bool saved = write([&] {
        if (!run("INSERT OR IGNORE INTO tags (name) VALUES (?)", {name}))
            return false;
        QSqlQuery lookup(database_);
        lookup.prepare("SELECT id, name FROM tags WHERE name = ?");
        lookup.addBindValue(name);
        if (!lookup.exec() || !lookup.next()) {
            error_ = lookup.lastError().text();
            return false;
        }
        const qint64 tagId = lookup.value(0).toLongLong();
        stored = lookup.value(1).toString();
        for (qint64 id : ids) {
            const Asset *asset = find(id);
            if (!asset || asset->tags.contains(stored, Qt::CaseInsensitive))
                continue;
            if (!run("INSERT OR IGNORE INTO asset_tags (asset_id, tag_id) VALUES (?, ?)", {id, tagId}))
                return false;
            changed.append(id);
        }
        return true;
    });
    if (!saved)
        return false;
    for (qint64 id : std::as_const(changed)) {
        Asset *asset = find(id);
        asset->tags.append(stored);
        asset->tags.sort(Qt::CaseInsensitive);
    }
    if (!changed.isEmpty()) {
        emit assetsUpdated(changed);
        emit tagsChanged();
    }
    return true;
}

bool Library::removeTag(const QVector<qint64> &ids, const QString &tag)
{
    QVector<qint64> changed;
    for (qint64 id : ids) {
        const Asset *asset = find(id);
        if (asset && asset->tags.contains(tag, Qt::CaseInsensitive))
            changed.append(id);
    }
    if (changed.isEmpty())
        return true;
    const bool saved = write([&] {
        for (qint64 id : std::as_const(changed)) {
            if (!run("DELETE FROM asset_tags WHERE asset_id = ? AND tag_id = (SELECT id FROM tags WHERE name = ?)",
                     {id, tag}))
                return false;
        }
        return run("DELETE FROM tags WHERE id NOT IN (SELECT tag_id FROM asset_tags)");
    });
    if (!saved)
        return false;
    for (qint64 id : std::as_const(changed)) {
        Asset *asset = find(id);
        asset->tags.removeAt(asset->tags.indexOf(tag, 0, Qt::CaseInsensitive));
    }
    emit assetsUpdated(changed);
    emit tagsChanged();
    return true;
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
    if (clean.isEmpty() || !isOpen())
        return 0;
    for (const Collection &existing : collections()) {
        if (existing.name.compare(clean, Qt::CaseInsensitive) == 0)
            return 0; // The name is taken; not a failure worth a warning.
    }
    qint64 id = 0;
    const bool saved = write([&] {
        QSqlQuery insert(database_);
        insert.prepare("INSERT INTO collections (name) VALUES (?)");
        insert.addBindValue(clean);
        if (!insert.exec()) {
            error_ = insert.lastError().text();
            return false;
        }
        id = insert.lastInsertId().toLongLong();
        return true;
    });
    if (!saved)
        return 0;
    emit collectionsChanged();
    return id;
}

void Library::renameCollection(qint64 collectionId, const QString &name)
{
    const QString clean = name.simplified();
    if (clean.isEmpty())
        return;
    for (const Collection &existing : collections()) {
        if (existing.id != collectionId && existing.name.compare(clean, Qt::CaseInsensitive) == 0)
            return; // The name is taken.
    }
    if (write([&] { return run("UPDATE collections SET name = ? WHERE id = ?", {clean, collectionId}); }))
        emit collectionsChanged();
}

void Library::deleteCollection(qint64 collectionId)
{
    if (write([&] { return run("DELETE FROM collections WHERE id = ?", {collectionId}); }))
        emit collectionsChanged();
}

void Library::addToCollection(qint64 collectionId, const QVector<qint64> &ids)
{
    const bool saved = write([&] {
        for (qint64 id : ids) {
            if (!run("INSERT OR IGNORE INTO collection_assets (collection_id, asset_id) VALUES (?, ?)",
                     {collectionId, id}))
                return false;
        }
        return true;
    });
    if (saved)
        emit collectionsChanged();
}

void Library::removeFromCollection(qint64 collectionId, const QVector<qint64> &ids)
{
    const bool saved = write([&] {
        for (qint64 id : ids) {
            if (!run("DELETE FROM collection_assets WHERE collection_id = ? AND asset_id = ?", {collectionId, id}))
                return false;
        }
        return true;
    });
    if (saved)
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
