#include "legacy_import.h"
#include "library.h"
#include <QDateTime>
#include <QFile>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QUuid>

namespace hdr {

namespace {

const QString FavoritesKey = QStringLiteral("legacy.favorites");
const QString RecentKey = QStringLiteral("legacy.recent");

QJsonDocument readJson(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    return QJsonDocument::fromJson(file.readAll());
}

QStringList readFolders(const QString &databasePath)
{
    QStringList folders;
    if (!QFile::exists(databasePath))
        return folders;
    const QString connection = "legacy-" + QUuid::createUuid().toString(QUuid::WithoutBraces);
    {
        QSqlDatabase database = QSqlDatabase::addDatabase("QSQLITE", connection);
        database.setDatabaseName(databasePath);
        database.setConnectOptions("QSQLITE_OPEN_READONLY");
        if (database.open()) {
            QSqlQuery query(database);
            query.exec("SELECT path FROM roots ORDER BY path");
            while (query.next())
                folders << normalizedPath(query.value(0).toString());
        }
    }
    QSqlDatabase::removeDatabase(connection);
    return folders;
}

QStringList stored(const Library &library, const QString &key)
{
    QStringList paths;
    for (const QJsonValue &value : QJsonDocument::fromJson(library.setting(key).toUtf8()).array())
        paths << value.toString();
    return paths;
}

void store(Library &library, const QString &key, const QStringList &paths)
{
    library.setSetting(key, paths.isEmpty() ? QString()
                                            : QString::fromUtf8(QJsonDocument(QJsonArray::fromStringList(paths)).toJson(QJsonDocument::Compact)));
}

} // namespace

LegacyData readLegacyData(const QString &directory)
{
    LegacyData data;
    data.folders = readFolders(directory + "/catalog.sqlite");
    const QJsonObject favorites = readJson(directory + "/favorites.json").object();
    for (auto it = favorites.begin(); it != favorites.end(); ++it) {
        if (it.value().toBool())
            data.favorites << normalizedPath(it.key());
    }
    for (const QJsonValue &value : readJson(directory + "/recent-previews.json").array())
        data.recent << normalizedPath(value.toString());
    return data;
}

void storeLegacyMarks(Library &library, const LegacyData &data)
{
    store(library, FavoritesKey, data.favorites);
    store(library, RecentKey, data.recent);
}

int applyLegacyMarks(Library &library)
{
    const QStringList favorites = stored(library, FavoritesKey);
    const QStringList recent = stored(library, RecentKey);
    if (favorites.isEmpty() && recent.isEmpty())
        return 0;

    // The old version stored paths in folded case on Windows.
    QHash<QString, qint64> idByPath;
    for (const Asset &asset : library.assets())
        idByPath.insert(asset.path.toLower(), asset.id);

    QVector<qint64> found;
    QStringList waitingFavorites;
    for (const QString &path : favorites) {
        const qint64 id = idByPath.value(path.toLower());
        if (id)
            found << id;
        else
            waitingFavorites << path;
    }
    if (!found.isEmpty())
        library.setFavorite(found, true);
    int marked = int(found.size());

    // Oldest first, so the most recent one ends up with the latest time. An
    // asset the user already opened in this version keeps its newer time.
    QStringList waitingRecent;
    // One millisecond apart, ending just before now, to keep the order.
    qint64 when = QDateTime::currentMSecsSinceEpoch() - recent.size();
    for (auto it = recent.crbegin(); it != recent.crend(); ++it) {
        ++when;
        const qint64 id = idByPath.value(it->toLower());
        if (!id) {
            waitingRecent.prepend(*it);
            continue;
        }
        if (library.asset(id)->previewed == 0) {
            library.recordPreview(id, when);
            ++marked;
        }
    }
    if (waitingFavorites != favorites)
        store(library, FavoritesKey, waitingFavorites);
    if (waitingRecent != recent)
        store(library, RecentKey, waitingRecent);
    return marked;
}

} // namespace hdr
