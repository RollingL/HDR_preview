#include "asset_list_model.h"
#include "folder_scanner.h"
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

    void scannedSizeAndTimeAreTheFilesOwn()
    {
        // The thumbnail cache and the catalogue go by these two values.
        QTemporaryDir files;
        const QDateTime odd(QDate(2023, 1, 2), QTime(3, 4, 5, 678), QTimeZone::UTC);
        for (const char *name : {"a.hdr", "素材 b.exr"}) {
            touch(files.filePath(name), QByteArray(name).repeated(100));
            QFile file(files.filePath(name));
            QVERIFY(file.open(QIODevice::ReadWrite));
            QVERIFY(file.setFileTime(odd, QFileDevice::FileModificationTime));
        }
        touch(files.filePath("now.hdr"));
        const QVector<ScannedFile> found = scan(files.path());
        QCOMPARE(found.size(), 3);
        for (const ScannedFile &file : found) {
            const QFileInfo info(file.path);
            QCOMPARE(file.size, info.size());
            QCOMPARE(file.modified, info.lastModified(QTimeZone::UTC).toMSecsSinceEpoch());
        }
    }

    void newFilesDoNotResetTheView()
    {
        QTemporaryDir data, files;
        for (const char *name : {"b.hdr", "d.hdr", "f.hdr", "h.hdr"})
            touch(files.filePath(name));
        Library library;
        QVERIFY(library.open(data.path()));
        const qint64 folder = library.addFolder(files.path());
        library.applyScan(folder, scan(files.path()), true);
        AssetListModel model(&library, nullptr);
        model.select(2); // f.hdr
        const qint64 chosen = model.currentId();
        QSignalSpy reset(&model, &QAbstractItemModel::modelReset);
        QSignalSpy inserted(&model, &QAbstractItemModel::rowsInserted);
        QSignalSpy removed(&model, &QAbstractItemModel::rowsRemoved);

        for (const char *name : {"a.hdr", "e.hdr", "e2.hdr", "z.hdr"})
            touch(files.filePath(name));
        QVERIFY(QFile::remove(files.filePath("b.hdr")));
        QVERIFY(QFile::remove(files.filePath("d.hdr")));
        library.applyScan(folder, scan(files.path()), true);
        QCOMPARE(names(model), QStringList({"a.hdr", "e.hdr", "e2.hdr", "f.hdr", "h.hdr", "z.hdr"}));
        QCOMPARE(removed.size(), 1);  // b and d together
        QCOMPARE(inserted.size(), 2); // a, e and e2 together; then z
        QCOMPARE(reset.size(), 0);
        QCOMPARE(model.currentId(), chosen);
        QCOMPARE(model.rowOf(chosen), 3);
        for (int row = 0; row < model.count(); ++row)
            QCOMPARE(model.rowOf(model.idAt(row)), row);

        // Another list is another list: that one starts at its top.
        model.setSearch("e2.hdr");
        QCOMPARE(reset.size(), 1);
        QCOMPARE(names(model), QStringList({"e2.hdr"}));
    }

    // Sorted by resolution or colour, the order changes again and again while
    // thumbnails are made. The user may be looking at the middle of the list.
    void anotherOrderDoesNotResetTheView()
    {
        QTemporaryDir data, files;
        for (const char *name : {"a.hdr", "b.hdr", "c.hdr", "d.hdr", "e.hdr", "f.hdr"})
            touch(files.filePath(name));
        Library library;
        QVERIFY(library.open(data.path()));
        const qint64 folder = library.addFolder(files.path());
        library.applyScan(folder, scan(files.path()), true);
        AssetListModel model(&library, nullptr);
        model.setSort(AssetListModel::Sort::Resolution, false);
        model.select(model.rowOf(idOf(library, "c.hdr")));
        QSignalSpy reset(&model, &QAbstractItemModel::modelReset);
        const auto consistent = [&] {
            for (int row = 0; row < model.count(); ++row) {
                if (model.rowOf(model.idAt(row)) != row)
                    return false;
            }
            return true;
        };

        const auto size = [&](const char *name, int width) {
            library.setImageInfos({{idOf(library, name), width, width / 2, "hdr", {}, {}, false}});
        };
        size("a.hdr", 4096);
        QTRY_COMPARE(names(model), QStringList({"b.hdr", "c.hdr", "d.hdr", "e.hdr", "f.hdr", "a.hdr"}));
        size("b.hdr", 8192);
        size("d.hdr", 2048);
        QTRY_COMPARE(names(model), QStringList({"c.hdr", "e.hdr", "f.hdr", "d.hdr", "a.hdr", "b.hdr"}));
        QVERIFY(consistent());

        // The same with files that come and go at the same moment.
        const auto rescan = [&] { library.applyScan(folder, scan(files.path()), true); };
        size("e.hdr", 1024);
        touch(files.filePath("g.hdr"));
        touch(files.filePath("h.hdr"));
        QVERIFY(QFile::remove(files.filePath("a.hdr")));
        rescan();
        QCOMPARE(names(model), QStringList({"c.hdr", "f.hdr", "g.hdr", "h.hdr", "e.hdr", "d.hdr", "b.hdr"}));
        QVERIFY(consistent());
        size("c.hdr", 16384);
        for (const char *name : {"f.hdr", "g.hdr"})
            QVERIFY(QFile::remove(files.filePath(name)));
        rescan();
        QCOMPARE(names(model), QStringList({"h.hdr", "e.hdr", "d.hdr", "b.hdr", "c.hdr"}));
        QVERIFY(consistent());
        QCOMPARE(model.currentId(), idOf(library, "c.hdr"));

        // Ordered by colour the colours arrive one by one, too.
        model.setMatchColor(QColor(255, 128, 0));
        reset.clear();
        library.setColors({{idOf(library, "d.hdr"), "0.7000,0.0800,0.1200,0.7000;0.6000,-0.0300,-0.1200,0.3000"}});
        QTRY_COMPARE(names(model).first(), QString("d.hdr"));
        QVERIFY(consistent());
        QCOMPARE(reset.size(), 0);
    }

    void manyScatteredFilesDoNotResetTheView()
    {
        QTemporaryDir data, files;
        for (int i = 0; i < 300; i += 2)
            touch(files.filePath(QString("%1.hdr").arg(i)));
        Library library;
        QVERIFY(library.open(data.path()));
        const qint64 folder = library.addFolder(files.path());
        library.applyScan(folder, scan(files.path()), true);
        AssetListModel model(&library, nullptr);
        QSignalSpy reset(&model, &QAbstractItemModel::modelReset);
        for (int i = 1; i < 300; i += 2)
            touch(files.filePath(QString("%1.hdr").arg(i)));
        library.applyScan(folder, scan(files.path()), true);
        QCOMPARE(model.count(), 300);
        for (int row = 0; row < 300; ++row)
            QCOMPARE(model.rowOf(idOf(library, QString("%1.hdr").arg(row))), row);
        QCOMPARE(reset.size(), 0);
    }

    void selectingWithShiftSurvivesNewFiles()
    {
        QTemporaryDir data, files;
        for (const char *name : {"b.hdr", "c.hdr", "d.hdr", "e.hdr", "f.hdr"})
            touch(files.filePath(name));
        Library library;
        QVERIFY(library.open(data.path()));
        const qint64 folder = library.addFolder(files.path());
        library.applyScan(folder, scan(files.path()), true);
        AssetListModel model(&library, nullptr);
        model.select(1); // c.hdr
        model.select(2, false, true);
        touch(files.filePath("a.hdr"));
        library.applyScan(folder, scan(files.path()), true);
        model.select(4, false, true); // e.hdr, one further down than before
        QCOMPARE(model.selectionCount(), 3);
        QCOMPARE(model.selectedIds().first(), idOf(library, "c.hdr"));
    }

    void temporaryFailuresAreNotRemembered()
    {
        QTemporaryDir data, files;
        touch(files.filePath("a.hdr"));
        touch(files.filePath("b.hdr"));
        qint64 away = 0, broken = 0;
        {
            Library library;
            QVERIFY(library.open(data.path()));
            const qint64 folder = library.addFolder(files.path());
            library.applyScan(folder, scan(files.path()), true);
            away = idOf(library, "a.hdr");
            broken = idOf(library, "b.hdr");
            QSignalSpy updated(&library, &Library::assetsUpdated);
            library.setImageInfos({{away, 0, 0, {}, "out of reach", {}, true}, {broken, 0, 0, {}, "damaged", {}}});
            QCOMPARE(updated.size(), 1);
            QCOMPARE(library.asset(away)->error, QString("out of reach"));
            QVERIFY(library.asset(away)->retry);
            QVERIFY(!library.asset(broken)->retry);
        }
        Library library;
        QVERIFY(library.open(data.path()));
        QVERIFY(library.asset(away)->error.isEmpty());
        QCOMPARE(library.asset(broken)->error, QString("damaged"));
    }

    void namesWithNumbersSortTheSameInEveryLocale()
    {
        QTemporaryDir data, files;
        for (const char *name : {"sky10.hdr", "sky2.hdr", "sky1.hdr"})
            touch(files.filePath(name));
        Library library;
        QVERIFY(library.open(data.path()));
        const qint64 folder = library.addFolder(files.path());
        library.applyScan(folder, scan(files.path()), true);
        const QLocale before;
        for (const QLocale &locale : {QLocale::c(), QLocale(QLocale::Chinese, QLocale::China), QLocale(QLocale::English)}) {
            QLocale::setDefault(locale);
            AssetListModel model(&library, nullptr);
            QCOMPARE(names(model), QStringList({"sky1.hdr", "sky2.hdr", "sky10.hdr"}));
        }
        QLocale::setDefault(before);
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
        QCOMPARE(spy.first().at(1).toString(), files.path());
        QCOMPARE(spy.first().at(2).value<ScanResult>().files.size(), 1);
        // The same id with another path is another scan (ids are reused after a removal).
        QTemporaryDir other;
        scanner.scan(3, files.path());
        scanner.scan(3, other.path());
        QTRY_COMPARE_WITH_TIMEOUT(spy.size(), 3, 10000);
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
        QVERIFY(data.problems.isEmpty());
        QCOMPARE(data.folders, QStringList{"D:/HDRI"});
        QCOMPARE(data.favorites, QStringList{"d:/hdri/a.hdr"});
        QCOMPARE(data.recent, (QStringList{"d:/hdri/b.hdr", "d:/hdri/a.hdr"}));
        QCOMPARE(QFileInfo(old.filePath("catalog.sqlite")).lastModified(), before);

        QTemporaryDir nothing;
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
        QVERIFY(storeLegacyMarks(library, old));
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

    void legacyDataThatCannotBeReadIsReported()
    {
        QTemporaryDir old;
        touch(old.filePath("favorites.json"), "{ broken");
        touch(old.filePath("recent-previews.json"), R"(["d:/a.hdr"])");
        touch(old.filePath("catalog.sqlite"), "this is not a database");
        const LegacyData data = readLegacyData(old.path());
        QCOMPARE(data.problems.size(), 2);
        QVERIFY(data.problems.join(' ').contains("favorites.json"));
        QVERIFY(data.problems.join(' ').contains("catalog.sqlite"));
        QCOMPARE(data.recent.size(), 1);
        // Nothing there at all is not a problem.
        QTemporaryDir nothing;
        QVERIFY(readLegacyData(nothing.path()).problems.isEmpty());
    }

    void legacyRecentKeepsItsOrderAcrossLateScans()
    {
        QTemporaryDir data;
        QTemporaryDir first;
        QTemporaryDir second;
        touch(first.filePath("older.hdr"));
        touch(first.filePath("opened_now.hdr"));
        touch(second.filePath("newest.hdr"));
        Library library;
        QVERIFY(library.open(data.path()));
        LegacyData old;
        old.recent = {second.filePath("newest.hdr"), first.filePath("older.hdr")};
        QVERIFY(storeLegacyMarks(library, old));

        // The folder with the older entry is scanned first...
        const qint64 a = library.addFolder(first.path());
        library.applyScan(a, scan(first.path()), true);
        applyLegacyMarks(library);
        // ...then the user opens something in this version...
        QTest::qWait(5);
        QVERIFY(library.recordPreview(idOf(library, "opened_now.hdr")));
        // ...and only then the folder with the newer old entry turns up.
        const qint64 b = library.addFolder(second.path());
        library.applyScan(b, scan(second.path()), true);
        applyLegacyMarks(library);

        const qint64 older = library.asset(idOf(library, "older.hdr"))->previewed;
        const qint64 newest = library.asset(idOf(library, "newest.hdr"))->previewed;
        const qint64 now = library.asset(idOf(library, "opened_now.hdr"))->previewed;
        QVERIFY(older > 0);
        QVERIFY(newest > older); // the old order holds
        QVERIFY(now > newest);   // and old history never jumps ahead of new use
    }

    void failedWritesChangeNothing()
    {
        QTemporaryDir data;
        QTemporaryDir files;
        touch(files.filePath("a.hdr"));
        Library library;
        QVERIFY(library.open(data.path()));
        const qint64 folder = library.addFolder(files.path());
        library.applyScan(folder, scan(files.path()), true);
        const qint64 id = idOf(library, "a.hdr");
        QVERIFY(library.setNote(id, "saved"));

        // Another program holds the database.
        {
            QSqlDatabase blocker = QSqlDatabase::addDatabase("QSQLITE", "blocker");
            blocker.setDatabaseName(data.filePath("library.sqlite"));
            QVERIFY(blocker.open());
            QSqlQuery lock(blocker);
            QVERIFY(lock.exec("BEGIN EXCLUSIVE"));

            QSignalSpy failed(&library, &Library::writeFailed);
            QSignalSpy updated(&library, &Library::assetsUpdated);
            QVERIFY(!library.setNote(id, "lost"));
            QVERIFY(!library.setFavorite({id}, true));
            QVERIFY(!library.addTag({id}, "sunny"));
            QVERIFY(!library.recordPreview(id));
            QCOMPARE(library.addFolder(data.path()), 0);
            QCOMPARE(library.createCollection("set"), 0);
            QCOMPARE(failed.size(), 6);
            QCOMPARE(updated.size(), 0);
            const Asset *asset = library.asset(id);
            QCOMPARE(asset->note, QString("saved"));
            QVERIFY(!asset->favorite && asset->tags.isEmpty() && asset->previewed == 0);
            QCOMPARE(library.folders().size(), 1);
            QVERIFY(lock.exec("ROLLBACK"));
        }
        QSqlDatabase::removeDatabase("blocker");

        // Once the database is free again the same change goes through.
        QVERIFY(library.setNote(id, "second try"));
        Library reopened;
        QVERIFY(reopened.open(data.path()));
        QCOMPARE(reopened.asset(id)->note, QString("second try"));
    }

    void dataFromANewerVersionIsLeftAlone()
    {
        QTemporaryDir data;
        QTemporaryDir files;
        {
            Library library;
            QVERIFY(library.open(data.path()));
        }
        {
            QSqlDatabase future = QSqlDatabase::addDatabase("QSQLITE", "future");
            future.setDatabaseName(data.filePath("library.sqlite"));
            QVERIFY(future.open());
            QSqlQuery query(future);
            QVERIFY(query.exec("PRAGMA user_version = 99"));
        }
        QSqlDatabase::removeDatabase("future");

        Library library;
        QVERIFY(!library.open(data.path()));
        QVERIFY(!library.isOpen());
        QVERIFY(!library.errorString().isEmpty());
        QCOMPARE(library.addFolder(files.path()), 0);
        QVERIFY(!library.setSetting("x", "y"));
        QVERIFY(library.folders().isEmpty());

        QSqlDatabase check = QSqlDatabase::addDatabase("QSQLITE", "check");
        check.setDatabaseName(data.filePath("library.sqlite"));
        QVERIFY(check.open());
        {
            QSqlQuery query(check);
            QVERIFY(query.exec("SELECT (SELECT COUNT(*) FROM folders) + (SELECT COUNT(*) FROM settings)"));
            QVERIFY(query.next());
            QCOMPARE(query.value(0).toInt(), 0);
        }
        check = {};
        QSqlDatabase::removeDatabase("check");
    }

    void unreadableSubfolderKeepsWhatIsInside()
    {
#ifdef Q_OS_WIN
        QSKIP("Folder permissions are taken away with chmod here");
#else
        QTemporaryDir data;
        QTemporaryDir files;
        touch(files.filePath("top.hdr"));
        touch(files.filePath("locked/favourite.hdr"));
        touch(files.filePath("locked/plain.hdr"));
        Library library;
        QVERIFY(library.open(data.path()));
        const qint64 folder = library.addFolder(files.path());
        std::atomic_bool cancelled{false};
        ScanResult result = scanFolder(files.path(), cancelled);
        QVERIFY(result.unreadable.isEmpty());
        library.applyScan(folder, result.files, true, result.unreadable);
        QCOMPARE(library.assets().size(), 3);
        QVERIFY(library.setFavorite({idOf(library, "favourite.hdr")}, true));
        QVERIFY(library.recordPreview(idOf(library, "plain.hdr")));

        QFile::setPermissions(files.filePath("locked"), QFileDevice::Permissions());
        result = scanFolder(files.path(), cancelled);
        QFile::setPermissions(files.filePath("locked"), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
        if (result.unreadable.isEmpty())
            QSKIP("This account can read folders without permission (root)");
        QVERIFY(result.reachable);
        QCOMPARE(result.unreadable, QStringList{normalizedPath(files.filePath("locked"))});
        QCOMPARE(result.files.size(), 1);

        library.applyScan(folder, result.files, true, result.unreadable);
        QCOMPARE(library.assets().size(), 3);
        QVERIFY(!library.asset(idOf(library, "favourite.hdr"))->missing);
        QVERIFY(library.asset(idOf(library, "plain.hdr"))->previewed > 0);
#endif
    }

    void missingStateIsAnnounced()
    {
        QTemporaryDir data;
        QTemporaryDir files;
        touch(files.filePath("kept.hdr"));
        Library library;
        QVERIFY(library.open(data.path()));
        const qint64 folder = library.addFolder(files.path());
        library.applyScan(folder, scan(files.path()), true);
        const qint64 id = idOf(library, "kept.hdr");
        library.setFavorite({id}, true);

        QSignalSpy updated(&library, &Library::assetsUpdated);
        QFile::remove(files.filePath("kept.hdr"));
        library.applyScan(folder, scan(files.path()), true);
        QVERIFY(library.asset(id)->missing);
        QCOMPARE(updated.size(), 1);
        QCOMPARE(updated.first().first().value<QVector<qint64>>(), QVector<qint64>{id});

        touch(files.filePath("kept.hdr"));
        library.applyScan(folder, scan(files.path()), true);
        QVERIFY(!library.asset(id)->missing);
        QCOMPARE(updated.size(), 2);
    }

    void sortingByResolutionFollowsNewSizes()
    {
        QTemporaryDir data;
        QTemporaryDir files;
        touch(files.filePath("a.hdr"));
        touch(files.filePath("b.hdr"));
        Library library;
        QVERIFY(library.open(data.path()));
        const qint64 folder = library.addFolder(files.path());
        library.applyScan(folder, scan(files.path()), true);
        ThumbnailService thumbnails(data.filePath("thumbs"));
        AssetListModel model(&library, &thumbnails);
        model.setSort(AssetListModel::Sort::Resolution, true);
        QCOMPARE(names(model), (QStringList{"a.hdr", "b.hdr"}));
        // The sizes become known later, as the thumbnails are made.
        library.setImageInfo(idOf(library, "a.hdr"), 1024, 512, "hdr", {});
        library.setImageInfo(idOf(library, "b.hdr"), 8192, 4096, "hdr", {});
        QTRY_COMPARE_WITH_TIMEOUT(names(model), (QStringList{"b.hdr", "a.hdr"}), 3000);
    }

    void foldersAreSpelledLikeOnDisk()
    {
        QTemporaryDir data;
        QTemporaryDir files;
        touch(files.filePath("MixedCase/Sub Folder/Sky.HDR"));
        const QString real = normalizedPath(files.filePath("MixedCase/Sub Folder"));
        if (!QFileInfo::exists(real.toLower()))
            QSKIP("This disk tells upper and lower case apart");
        QCOMPARE(trueCasePath(real.toLower()), trueCasePath(real));
        QVERIFY(trueCasePath(real.toLower()).endsWith("/MixedCase/Sub Folder"));
        // What does not exist is kept as typed.
        QVERIFY(trueCasePath(real.toLower() + "/Nothing/Here").endsWith("/MixedCase/Sub Folder/Nothing/Here"));

        // A folder that came over from 0.5.x in lower case is put right, with its assets.
        Library library;
        QVERIFY(library.open(data.path()));
        const qint64 folder = library.addFolder(real.toLower());
        library.applyScan(folder, {{real.toLower() + "/Sky.HDR", 1, 1}}, true);
        const qint64 id = idOf(library, "Sky.HDR");
        QVERIFY(library.setFavorite({id}, true));
        QVERIFY(library.recaseFolder(folder, trueCasePath(real.toLower())));
        QCOMPARE(library.folders().first().path, trueCasePath(real));
        QCOMPARE(library.asset(id)->path, trueCasePath(real) + "/Sky.HDR");
        QVERIFY(library.asset(id)->favorite);
        // Only the spelling may change.
        QVERIFY(!library.recaseFolder(folder, real + "/elsewhere"));
        Library reopened;
        QVERIFY(reopened.open(data.path()));
        QCOMPARE(reopened.asset(id)->path, trueCasePath(real) + "/Sky.HDR");
    }

    void recasingKeepsPathsWithEmojiWhole()
    {
        // Qt and SQLite measure "🌅" differently (two units, one character).
        QTemporaryDir data;
        Library library;
        QVERIFY(library.open(data.path()));
        const QString typed = QString::fromUtf8("/volumes/hdri🌅");
        const QString spelled = QString::fromUtf8("/Volumes/HDRI🌅");
        const qint64 folder = library.addFolder(typed);
        library.applyScan(folder, {{typed + "/Sky.HDR", 1, 1}, {typed + QString::fromUtf8("/子目录🌙/Moon.exr"), 1, 1}}, true);
        const qint64 id = idOf(library, "Sky.HDR");
        QVERIFY(library.setFavorite({id}, true));
        QVERIFY(library.recaseFolder(folder, spelled));
        QCOMPARE(library.asset(id)->path, spelled + "/Sky.HDR");

        Library reopened;
        QVERIFY(reopened.open(data.path()));
        QCOMPARE(reopened.asset(id)->path, spelled + "/Sky.HDR");
        QCOMPARE(reopened.asset(idOf(reopened, "Moon.exr"))->path, spelled + QString::fromUtf8("/子目录🌙/Moon.exr"));
        QVERIFY(reopened.asset(id)->favorite);
        // A scan of the same files finds the same assets again.
        reopened.applyScan(folder, {{spelled + "/Sky.HDR", 1, 1}, {spelled + QString::fromUtf8("/子目录🌙/Moon.exr"), 1, 1}}, true);
        QCOMPARE(reopened.assets().size(), 2);
        QCOMPARE(idOf(reopened, "Sky.HDR"), id);
    }

    void coloursAreKeptAndOrderTheList()
    {
        QTemporaryDir data;
        const QString blue = "0.6000,-0.0300,-0.1200,1.0000";
        const QString orange = "0.7000,0.0800,0.1200,0.7000;0.6000,-0.0300,-0.1200,0.3000";
        const QString green = "0.6000,-0.1200,0.1000,1.0000";
        qint64 sky = 0, dusk = 0, field = 0, unknown = 0;
        {
            Library library;
            QVERIFY(library.open(data.path()));
            const qint64 folder = library.addFolder("/hdri");
            library.applyScan(folder, {{"/hdri/a_field.hdr", 1, 1}, {"/hdri/b_dusk.hdr", 1, 1}, {"/hdri/c_sky.hdr", 1, 1},
                                       {"/hdri/d_unknown.hdr", 1, 1}}, true);
            sky = idOf(library, "c_sky.hdr");
            dusk = idOf(library, "b_dusk.hdr");
            field = idOf(library, "a_field.hdr");
            unknown = idOf(library, "d_unknown.hdr");
            // One arrives with the picture's size, the others in a batch.
            library.setImageInfo(sky, 2048, 1024, "hdr", {}, blue);
            QSignalSpy updated(&library, &Library::assetsUpdated);
            QVERIFY(library.setColors({{dusk, orange}, {field, green}, {unknown, "rubbish"}, {9999, blue}}));
            QCOMPARE(updated.size(), 1);
            QCOMPARE(updated.first().first().value<QVector<qint64>>().size(), 2);
            QCOMPARE(library.asset(dusk)->colors.size(), 2);
            QVERIFY(library.asset(unknown)->colors.isEmpty());
        }
        Library library;
        QVERIFY(library.open(data.path()));
        QCOMPARE(library.asset(sky)->colors.size(), 1);
        QCOMPARE(library.asset(sky)->width, 2048);
        QCOMPARE(library.asset(dusk)->colors.size(), 2);

        AssetListModel model(&library, nullptr);
        QCOMPARE(model.idAt(0), field); // by name
        model.setMatchColor(QColor("#5b9bea"));
        // Closest first; nothing is hidden; unknown colours come last.
        QCOMPARE(model.count(), 4);
        QCOMPARE(model.idAt(0), sky);
        QCOMPARE(model.idAt(1), dusk);
        QCOMPARE(model.idAt(2), field);
        QCOMPARE(model.idAt(3), unknown);
        model.setMatchColor(QColor("#ee8a3a"));
        QCOMPARE(model.idAt(0), dusk);
        QCOMPARE(model.idAt(3), unknown);
        // Filters still apply while ordering by colour.
        model.setSearch("sky");
        QCOMPARE(model.count(), 1);
        model.setSearch({});
        model.setMatchColor(QColor());
        QCOMPARE(model.idAt(0), field);

        // A file that changed on disk loses its colours until it is read again.
        library.applyScan(library.folders().first().id,
                          {{"/hdri/a_field.hdr", 1, 1}, {"/hdri/b_dusk.hdr", 1, 1}, {"/hdri/c_sky.hdr", 2, 2},
                           {"/hdri/d_unknown.hdr", 1, 1}}, true);
        QVERIFY(library.asset(sky)->colors.isEmpty());
        QCOMPARE(library.asset(dusk)->colors.size(), 2);
    }

    void colourPreviewKeepsSelectionAndRestoresOnlyCurrentMembers()
    {
        QTemporaryDir data;
        Library library;
        QVERIFY(library.open(data.path()));
        const auto folder = library.addFolder("/hdri");
        library.applyScan(folder, {{"/hdri/sky10.hdr", 5, 1}, {"/hdri/sky2.hdr", 3, 1},
                                   {"/hdri/dusk.hdr", 4, 1}, {"/hdri/empty.hdr", 6, 1}}, true);
        const auto sky2 = idOf(library, "sky2.hdr");
        const auto sky10 = idOf(library, "sky10.hdr");
        const auto dusk = idOf(library, "dusk.hdr");
        const QString blue = "0.6000,-0.0300,-0.1200,1.0000";
        QVERIFY(library.setColors({{sky2, blue}, {sky10, blue}, {dusk, "0.7000,0.0800,0.1200,1.0000"}}));
        AssetListModel model(&library, nullptr);
        model.setSort(AssetListModel::Sort::Size, true);
        model.select(model.rowOf(sky10));
        model.select(model.rowOf(dusk), true);
        const auto original = model.ids();
        QSignalSpy resets(&model, &QAbstractItemModel::modelReset);
        QSignalSpy changed(&model, &QAbstractItemModel::dataChanged);
        const QColor sky("#5b9bea"), sunset("#ee8a3a");
        model.previewMatchColor(sky);
        QCOMPARE(names(model), QStringList({"sky2.hdr", "sky10.hdr", "dusk.hdr", "empty.hdr"}));
        QCOMPARE(model.currentId(), dusk);
        QCOMPARE(model.rowOf(sky10), 1);
        QCOMPARE(model.selectionCount(), 2);
        QVERIFY(!model.matchColor().isValid());
        model.previewMatchColor(sky);
        QCOMPARE(changed.size(), 1);
        model.cancelColorPreview();
        QCOMPARE(model.ids(), original);
        QCOMPARE(model.rowOf(dusk), 2);
        model.previewMatchColor(sunset);
        QCOMPARE(model.idAt(0), dusk);
        model.setMatchColor(sunset);
        model.cancelColorPreview();
        QCOMPARE(model.matchColor(), sunset);
        QCOMPARE(model.idAt(0), dusk);
        QCOMPARE(resets.size(), 0);

        model.previewMatchColor(sky);
        model.setSearch("sky");
        model.cancelColorPreview();
        QCOMPARE(model.matchColor(), sunset);
        QCOMPARE(names(model), QStringList({"sky2.hdr", "sky10.hdr"}));
        model.setMatchColor({});
        QCOMPARE(names(model), QStringList({"sky10.hdr", "sky2.hdr"}));
        model.setSearch("absent");
        model.previewMatchColor(sky);
        model.cancelColorPreview();
        QCOMPARE(model.count(), 0);
    }

    void aLibraryFromBeforeColoursIsUpgraded()
    {
        // The tables exactly as version 2 of the app made them.
        QTemporaryDir data;
        {
            QSqlDatabase database = QSqlDatabase::addDatabase("QSQLITE", "version2");
            database.setDatabaseName(data.filePath("library.sqlite"));
            QVERIFY(database.open());
            QSqlQuery query(database);
            const QStringList statements = {
                "CREATE TABLE folders (id INTEGER PRIMARY KEY, path TEXT NOT NULL UNIQUE COLLATE NOCASE)",
                "CREATE TABLE assets ("
                " id INTEGER PRIMARY KEY,"
                " folder_id INTEGER NOT NULL REFERENCES folders(id) ON DELETE CASCADE,"
                " path TEXT NOT NULL UNIQUE COLLATE NOCASE,"
                " size INTEGER NOT NULL, modified INTEGER NOT NULL,"
                " width INTEGER NOT NULL DEFAULT 0, height INTEGER NOT NULL DEFAULT 0,"
                " format TEXT NOT NULL DEFAULT '', error TEXT NOT NULL DEFAULT '',"
                " missing INTEGER NOT NULL DEFAULT 0, favorite INTEGER NOT NULL DEFAULT 0,"
                " note TEXT NOT NULL DEFAULT '', added INTEGER NOT NULL, previewed INTEGER NOT NULL DEFAULT 0)",
                "CREATE TABLE tags (id INTEGER PRIMARY KEY, name TEXT NOT NULL UNIQUE COLLATE NOCASE)",
                "CREATE TABLE asset_tags ("
                " asset_id INTEGER NOT NULL REFERENCES assets(id) ON DELETE CASCADE,"
                " tag_id INTEGER NOT NULL REFERENCES tags(id) ON DELETE CASCADE,"
                " PRIMARY KEY (asset_id, tag_id))",
                "CREATE TABLE collections (id INTEGER PRIMARY KEY, name TEXT NOT NULL UNIQUE COLLATE NOCASE)",
                "CREATE TABLE collection_assets ("
                " collection_id INTEGER NOT NULL REFERENCES collections(id) ON DELETE CASCADE,"
                " asset_id INTEGER NOT NULL REFERENCES assets(id) ON DELETE CASCADE,"
                " PRIMARY KEY (collection_id, asset_id))",
                "CREATE TABLE settings (key TEXT PRIMARY KEY, value TEXT NOT NULL)",
                "INSERT INTO folders (id, path) VALUES (1, '/hdri')",
                "INSERT INTO assets (id, folder_id, path, size, modified, width, height, format, favorite, note, added)"
                " VALUES (7, 1, '/hdri/sky.hdr', 10, 20, 4096, 2048, 'hdr', 1, 'keep me', 5)",
                "INSERT INTO tags (id, name) VALUES (1, 'outdoor')",
                "INSERT INTO asset_tags VALUES (7, 1)",
                "PRAGMA user_version = 2",
            };
            for (const QString &statement : statements)
                QVERIFY2(query.exec(statement), qPrintable(statement));
            database.close();
        }
        QSqlDatabase::removeDatabase("version2");

        Library library;
        QVERIFY2(library.open(data.path()), qPrintable(library.errorString()));
        const Asset *sky = library.asset(7);
        QVERIFY(sky);
        QVERIFY(sky->favorite);
        QCOMPARE(sky->note, QString("keep me"));
        QCOMPARE(sky->tags, QStringList{"outdoor"});
        QCOMPARE(sky->width, 4096);
        QVERIFY(sky->colors.isEmpty());
        QVERIFY(library.setColors({{7, "0.6000,-0.0300,-0.1200,1.0000"}}));
        Library again;
        QVERIFY(again.open(data.path()));
        QCOMPARE(again.asset(7)->colors.size(), 1);
        QVERIFY(again.asset(7)->favorite);
    }
};

QTEST_GUILESS_MAIN(LibraryTest)
#include "test_library.moc"
