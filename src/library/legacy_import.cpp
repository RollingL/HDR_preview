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

// Empty document when the file does not exist. A file that exists but cannot
// be opened or parsed is added to `problems`.
QJsonDocument readJson(const QString &path, QStringList *problems)
{
    QFile file(path);
    if (!file.exists())
        return {};
    QJsonParseError parse;
    QJsonDocument document;
    if (file.open(QIODevice::ReadOnly))
        document = QJsonDocument::fromJson(file.readAll(), &parse);
    if (!file.isOpen() || parse.error != QJsonParseError::NoError)
        problems->append(path);
    return document;
}

QStringList readFolders(const QString &databasePath, QStringList *problems)
{
    QStringList folders;
    if (!QFile::exists(databasePath))
        return folders;
    bool ok = false;
    const QString connection = "legacy-" + QUuid::createUuid().toString(QUuid::WithoutBraces);
    {
        QSqlDatabase database = QSqlDatabase::addDatabase("QSQLITE", connection);
        database.setDatabaseName(databasePath);
        database.setConnectOptions("QSQLITE_OPEN_READONLY");
        if (database.open()) {
            QSqlQuery query(database);
            ok = query.exec("SELECT path FROM roots ORDER BY path");
            while (query.next())
                folders << normalizedPath(query.value(0).toString());
        }
    }
    QSqlDatabase::removeDatabase(connection);
    if (!ok)
        problems->append(databasePath);
    return folders;
}

QJsonArray stored(const Library &library, const QString &key)
{
    return QJsonDocument::fromJson(library.setting(key).toUtf8()).array();
}

bool store(Library &library, const QString &key, const QJsonArray &values)
{
    return library.setSetting(key, values.isEmpty() ? QString()
                                                      : QString::fromUtf8(QJsonDocument(values).toJson(QJsonDocument::Compact)));
}

} // namespace

LegacyData readLegacyData(const QString &directory)
{
    LegacyData data;
    data.folders = readFolders(directory + "/catalog.sqlite", &data.problems);
    const QJsonObject favorites = readJson(directory + "/favorites.json", &data.problems).object();
    for (auto it = favorites.begin(); it != favorites.end(); ++it) {
        if (it.value().toBool())
            data.favorites << normalizedPath(it.key());
    }
    for (const QJsonValue &value : readJson(directory + "/recent-previews.json", &data.problems).array())
        data.recent << normalizedPath(value.toString());
    return data;
}

bool storeLegacyMarks(Library &library, const LegacyData &data)
{
    // Newest first in the old file; give the newest the latest time.
    QJsonArray recent;
    const qint64 newest = QDateTime::currentMSecsSinceEpoch() - 1;
    for (qsizetype i = 0; i < data.recent.size(); ++i)
        recent.append(QJsonArray{data.recent[i], double(newest - i)});
    return store(library, FavoritesKey, QJsonArray::fromStringList(data.favorites))
        && store(library, RecentKey, recent);
}

int applyLegacyMarks(Library &library)
{
    const QJsonArray favorites = stored(library, FavoritesKey);
    const QJsonArray recent = stored(library, RecentKey);
    if (favorites.isEmpty() && recent.isEmpty())
        return 0;

    // The old version stored paths in folded case on Windows.
    QHash<QString, qint64> idByPath;
    for (const Asset &asset : library.assets())
        idByPath.insert(asset.path.toLower(), asset.id);

    int marked = 0;
    QVector<qint64> found;
    QJsonArray waitingFavorites;
    for (const QJsonValue &value : favorites) {
        const qint64 id = idByPath.value(value.toString().toLower());
        if (id)
            found << id;
        else
            waitingFavorites.append(value);
    }
    if (!found.isEmpty()) {
        if (!library.setFavorite(found, true))
            return 0; // Could not be saved; everything stays for the next try.
        marked += int(found.size());
    }

    QJsonArray waitingRecent;
    for (const QJsonValue &value : recent) {
        const QJsonArray entry = value.toArray();
        const qint64 id = idByPath.value(entry.at(0).toString().toLower());
        if (!id) {
            waitingRecent.append(value);
            continue;
        }
        // An asset the user already opened in this version keeps its newer time.
        if (library.asset(id)->previewed != 0)
            continue;
        if (library.recordPreview(id, qint64(entry.at(1).toDouble())))
            ++marked;
        else
            waitingRecent.append(value);
    }
    if (waitingFavorites != favorites)
        store(library, FavoritesKey, waitingFavorites);
    if (waitingRecent != recent)
        store(library, RecentKey, waitingRecent);
    return marked;
}

} // namespace hdr
