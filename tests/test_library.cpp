#include "asset_list_model.h"
#include "folder_scanner.h"
#include "folder_watcher.h"
#include "legacy_import.h"
#include "library.h"
#include <QSignalSpy>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QtTest>

using namespace hdr;

namespace {

void touch(const QString &path, const QByteArray &content = "x")
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(content);
}

QVector<ScannedFile> scan(const QString &folder)
{
    std::atomic_bool cancelled{false};
    return scanFolder(folder, cancelled).files;
}

qint64 idOf(const Library &library, const QString &name)
{
    for (const Asset &asset : library.assets()) {
        if (asset.name() == name)
            return asset.id;
    }
    return 0;
}

QStringList names(const AssetListModel &model)
{
    QStringList result;
    for (int row = 0; row < model.count(); ++row)
        result << model.data(model.index(row), AssetListModel::NameRole).toString();
    return result;
}

} // namespace

class LibraryTest : public QObject {
    Q_OBJECT
private slots:
    void scannerFindsOnlyHdrAndExr()
    {
        QTemporaryDir files;
        touch(files.filePath("a.hdr"));
        touch(files.filePath("sub/deep/b.EXR"));
        touch(files.filePath("notes.txt"));
        std::atomic_bool cancelled{false};
        const ScanResult result = scanFolder(files.path(), cancelled);
        QVERIFY(result.reachable);
        QCOMPARE(result.files.size(), 2);
        QCOMPARE(result.directories.size(), 3);
        QVERIFY(!scanFolder(files.filePath("nowhere"), cancelled).reachable);
    }

    void foldersDoNotOverlap()
    {
        QTemporaryDir data, files;
        QDir().mkpath(files.filePath("parent/child"));
        Library library;
        QVERIFY(library.open(data.path()));
        const qint64 child = library.addFolder(files.filePath("parent/child"));
        QVERIFY(child != 0);
        QCOMPARE(library.addFolder(files.filePath("parent/child")), 0);
        touch(files.filePath("parent/child/a.hdr"));
        library.applyScan(child, scan(files.filePath("parent/child")), true);
        // Adding the parent absorbs the child and keeps its assets.
        const qint64 parent = library.addFolder(files.filePath("parent"));
        QVERIFY(parent != 0);
        QCOMPARE(library.folders().size(), 1);
        QCOMPARE(library.assets().size(), 1);
        QCOMPARE(library.assets().first().folderId, parent);
        QCOMPARE(library.addFolder(files.filePath("parent/child")), 0);
    }

    void scanAddsUpdatesAndRemoves()
    {
        QTemporaryDir data, files;
        touch(files.filePath("a.hdr"));
        touch(files.filePath("b.exr"));
        touch(files.filePath("c.exr"));
        Library library;
        QVERIFY(library.open(data.path()));
        const qint64 folder = library.addFolder(files.path());
        library.applyScan(folder, scan(files.path()), true);
        QCOMPARE(library.assets().size(), 3);

        const qint64 a = idOf(library, "a.hdr");
        const qint64 b = idOf(library, "b.exr");
        library.setImageInfo(a, 100, 50, "hdr", {});
        library.setFavorite({b}, true);

        // a is replaced, b (a favourite) and c (plain) disappear.
        touch(files.filePath("a.hdr"), "longer content");
        QFile::remove(files.filePath("b.exr"));
        QFile::remove(files.filePath("c.exr"));
        library.applyScan(folder, scan(files.path()), true);
        QCOMPARE(library.assets().size(), 2);
        QCOMPARE(library.asset(a)->width, 0); // must be read again
        QVERIFY(library.asset(b)->missing);   // kept because it carries user data
        QCOMPARE(idOf(library, "c.exr"), 0);

        // It comes back.
        touch(files.filePath("b.exr"));
        library.applyScan(folder, scan(files.path()), true);
        QVERIFY(!library.asset(b)->missing);
        QVERIFY(library.asset(b)->favorite);
    }

    void unreachableFolderKeepsEverything()
    {
        QTemporaryDir data, files;
        touch(files.filePath("a.hdr"));
        Library library;
        QVERIFY(library.open(data.path()));
        const qint64 folder = library.addFolder(files.path());
        library.applyScan(folder, scan(files.path()), true);
        library.applyScan(folder, {}, false);
        QCOMPARE(library.assets().size(), 1);
        QVERIFY(!library.assets().first().missing);
        QVERIFY(library.folders().first().offline);
    }

    void userDataSurvivesReopen()
    {
        QTemporaryDir data, files;
        touch(files.filePath("a.hdr"));
        touch(files.filePath("b.hdr"));
        qint64 a = 0, collection = 0;
        {
            Library library;
            QVERIFY(library.open(data.path()));
            const qint64 folder = library.addFolder(files.path());
            library.applyScan(folder, scan(files.path()), true);
            a = idOf(library, "a.hdr");
            library.setFavorite({a}, true);
            library.setNote(a, "屋顶机位");
            library.addTag({a, idOf(library, "b.hdr")}, "Sunset");
            library.addTag({a}, "sunset"); // same tag, different case
            library.addTag({a}, "室内");
            collection = library.createCollection("项目 A");
            QCOMPARE(library.createCollection("项目 a"), 0); // name taken
            library.addToCollection(collection, {a});
            library.recordPreview(a);
        }
        Library library;
        QVERIFY(library.open(data.path()));
        const Asset *asset = library.asset(a);
        QVERIFY(asset);
        QVERIFY(asset->favorite);
        QCOMPARE(asset->note, QString("屋顶机位"));
        QCOMPARE(asset->tags, QStringList({"Sunset", "室内"}));
        QVERIFY(asset->previewed > 0);
        QCOMPARE(library.tags().size(), 2);
        QCOMPARE(library.tags().first().count, 2);
        QCOMPARE(library.collections().first().count, 1);
        QCOMPARE(library.collectionsOf(a).size(), 1);
        QVERIFY(library.collectionAssets(collection).contains(a));

        library.removeTag({a}, "SUNSET");
        QCOMPARE(library.asset(a)->tags, QStringList({"室内"}));
        library.removeTag({idOf(library, "b.hdr")}, "Sunset");
        QCOMPARE(library.tags().size(), 1); // unused tags vanish
        library.deleteCollection(collection);
        QVERIFY(library.collections().isEmpty());
        QVERIFY(library.asset(a)); // deleting a collection never deletes assets
    }

    void removingFolderLeavesFilesOnDisk()
    {
        QTemporaryDir data, files;
        touch(files.filePath("a.hdr"));
        Library library;
        QVERIFY(library.open(data.path()));
        const qint64 folder = library.addFolder(files.path());
        library.applyScan(folder, scan(files.path()), true);
        library.addTag({idOf(library, "a.hdr")}, "x");
        library.removeFolder(folder);
        QVERIFY(library.assets().isEmpty());
        QVERIFY(library.tags().isEmpty());
        QVERIFY(QFile::exists(files.filePath("a.hdr")));
    }

    void modelFiltersSortsAndSelects()
    {
        QTemporaryDir data, files;
        for (const char *name : {"sky10.hdr", "sky2.hdr", "studio.exr", "sub/night.exr"})
            touch(files.filePath(name));
        Library library;
        QVERIFY(library.open(data.path()));
        const qint64 folder = library.addFolder(files.path());
        library.applyScan(folder, scan(files.path()), true);
        AssetListModel model(&library, nullptr);
        QCOMPARE(names(model), QStringList({"night.exr", "sky2.hdr", "sky10.hdr", "studio.exr"}));

        const qint64 studio = idOf(library, "studio.exr");
        const qint64 night = idOf(library, "night.exr");
        library.setImageInfo(studio, 8192, 4096, "exr", {});
        library.setImageInfo(night, 2048, 1024, "exr", {});
        library.addTag({night}, "夜景");
        library.setNote(studio, "柔光箱");

        model.setFormatFilter("exr");
        QCOMPARE(model.count(), 2);
        model.setMinimumWidth(4096);
        QCOMPARE(names(model), QStringList({"studio.exr"}));
        model.setMinimumWidth(0);
        model.setFormatFilter({});

        model.setSearch("夜景");
        QCOMPARE(names(model), QStringList({"night.exr"}));
        model.setSearch("柔光");
        QCOMPARE(names(model), QStringList({"studio.exr"}));
        model.setSearch("SKY");
        QCOMPARE(model.count(), 2);
        model.setSearch({});

        model.setSort(AssetListModel::Sort::Resolution, true);
        QCOMPARE(names(model).first(), QString("studio.exr"));
        model.setSort(AssetListModel::Sort::Name, false);

        model.setScope(AssetListModel::Scope::Folder, normalizedPath(files.filePath("sub")));
        QCOMPARE(names(model), QStringList({"night.exr"}));
        model.setScope(AssetListModel::Scope::Tag, "夜景");
        QCOMPARE(model.count(), 1);
        const qint64 collection = library.createCollection("c");
        model.setScope(AssetListModel::Scope::Collection, collection);
        QCOMPARE(model.count(), 0);
        library.addToCollection(collection, {studio});
        QCOMPARE(names(model), QStringList({"studio.exr"}));
        library.recordPreview(night);
        model.setScope(AssetListModel::Scope::Recent);
        QCOMPARE(names(model), QStringList({"night.exr"}));

        model.setScope(AssetListModel::Scope::All);
        model.select(0);
        model.select(2, false, true); // shift-click
        QCOMPARE(model.selectionCount(), 3);
        model.select(1, true); // ctrl-click removes one
        QCOMPARE(model.selectionCount(), 2);
        QCOMPARE(model.selectedIds().size(), 2);
        model.select(3);
        QCOMPARE(model.selectedIds(), QVector<qint64>({studio}));
        QCOMPARE(model.currentId(), studio);
        model.selectAll();
        QCOMPARE(model.selectionCount(), 4);
    }

    void watcherAsksForRescan()
    {
        QTemporaryDir files;
        FolderWatcher watcher;
        watcher.setDelay(200);
        watcher.watch(7, {normalizedPath(files.path())});
        QSignalSpy spy(&watcher, &FolderWatcher::changed);
        touch(files.filePath("new.hdr"));
        QVERIFY(spy.wait(10000));
        QCOMPARE(spy.first().first().toLongLong(), 7);
    }

    void backgroundScanReports()
    {
        QTemporaryDir files;
        touch(files.filePath("a.hdr"));
        FolderScanner scanner;
        QSignalSpy spy(&scanner, &FolderScanner::finished);
        scanner.scan(3, files.path());
        scanner.scan(3, files.path()); // ignored while the first one runs
        QVERIFY(spy.wait(10000));
        QCOMPARE(spy.size(), 1);
        QCOMPARE(spy.first().at(1).value<ScanResult>().files.size(), 1);
        QVERIFY(!scanner.busy());
    }

    void legacyDataIsReadWithoutChangingIt()
    {
        QTemporaryDir old;
        {
            QSqlDatabase database = QSqlDatabase::addDatabase("QSQLITE", "legacy-fixture");
            database.setDatabaseName(old.filePath("catalog.sqlite"));
            QVERIFY(database.open());
            QSqlQuery query(database);
            QVERIFY(query.exec("CREATE TABLE roots(path TEXT PRIMARY KEY)"));
            QVERIFY(query.exec("INSERT INTO roots VALUES('D:/HDRI')"));
        }
        QSqlDatabase::removeDatabase("legacy-fixture");
        touch(old.filePath("favorites.json"), R"({"d:/hdri/a.hdr": true, "d:/hdri/b.hdr": false})");
        touch(old.filePath("recent-previews.json"), R"(["d:/hdri/b.hdr", "d:/hdri/a.hdr"])");
        const QDateTime before = QFileInfo(old.filePath("catalog.sqlite")).lastModified();

        const LegacyData data = readLegacyData(old.path());
        QCOMPARE(data.folders, QStringList{"D:/HDRI"});
        QCOMPARE(data.favorites, QStringList{"d:/hdri/a.hdr"});
        QCOMPARE(data.recent, (QStringList{"d:/hdri/b.hdr", "d:/hdri/a.hdr"}));
        QCOMPARE(QFileInfo(old.filePath("catalog.sqlite")).lastModified(), before);

        QTemporaryDir nothing;
        QVERIFY(readLegacyData(nothing.path()).isEmpty());
        touch(nothing.filePath("favorites.json"), "not json");
        QVERIFY(readLegacyData(nothing.path()).isEmpty());
    }

    void legacyMarksWaitUntilTheFilesAreScanned()
    {
        QTemporaryDir data;
        QTemporaryDir files;
        touch(files.filePath("A.hdr"));
        touch(files.filePath("b.hdr"));
        touch(files.filePath("c.hdr"));
        Library library;
        QVERIFY(library.open(data.path()));

        LegacyData old;
        // The old version stored paths in folded case on Windows.
        old.favorites = {files.filePath("a.hdr"), "/gone/elsewhere.hdr"};
        old.recent = {files.filePath("b.hdr"), files.filePath("c.hdr")}; // b was previewed last
        storeLegacyMarks(library, old);
        QCOMPARE(applyLegacyMarks(library), 0); // nothing scanned yet

        const qint64 folder = library.addFolder(files.path());
        library.applyScan(folder, scan(files.path()), true);
        QCOMPARE(applyLegacyMarks(library), 3);
        QVERIFY(library.asset(idOf(library, "A.hdr"))->favorite);
        QVERIFY(!library.asset(idOf(library, "b.hdr"))->favorite);
        QVERIFY(library.asset(idOf(library, "b.hdr"))->previewed > library.asset(idOf(library, "c.hdr"))->previewed);
        QCOMPARE(library.asset(idOf(library, "A.hdr"))->previewed, 0);

        // Applied marks are forgotten; the one whose file was not found stays for later.
        library.setFavorite({idOf(library, "A.hdr")}, false);
        QCOMPARE(applyLegacyMarks(library), 0);
        QVERIFY(!library.asset(idOf(library, "A.hdr"))->favorite);
        QVERIFY(library.setting("legacy.favorites").contains("elsewhere"));
        QVERIFY(library.setting("legacy.recent").isEmpty());
    }
};

QTEST_GUILESS_MAIN(LibraryTest)
#include "test_library.moc"
