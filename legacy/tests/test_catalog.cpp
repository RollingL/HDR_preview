#include "catalog.h"
#include "scan.h"
#include <QtTest>
#include <QTemporaryDir>
#include <QFile>
#include <QDir>
#include <QElapsedTimer>
#include <QProcess>
#include <QSqlQuery>
#include <QUuid>
#ifdef Q_OS_UNIX
#include <unistd.h>
#endif
using namespace hdr;
class CatalogTests final : public QObject {
    Q_OBJECT
    static Entry file(const QString &path) {
        QFile f(path); if(!f.open(QIODevice::WriteOnly)) return {};
        f.write("scan fixture"); f.close();
        Entry e; e.path=normalizedPath(path); e.version=fileVersion(e.path); e.format="hdr"; e.size=12; return e;
    }
    static DecodeResult decoded(const Entry &e) {
        DecodeResult r; r.path=e.path; r.version=e.version;
        r.metadata={{"width",4096},{"height",2048},{"channels",3},{"color","linear Rec.709"}};
        return r;
    }
private slots:
    void initTestCase() { qRegisterMetaType<Entries>(); }
    void invalidRecentHistoryIsPreserved_data() {
        QTest::addColumn<QByteArray>("contents");
        QTest::newRow("malformed") << QByteArray("[\"/art/prior.hdr\", broken");
        QTest::newRow("wrong-type") << QByteArray("{\"prior\":true}");
    }
    void invalidRecentHistoryIsPreserved() {
        QFETCH(QByteArray,contents);QTemporaryDir tmp;
        QFile history(tmp.filePath("recent-previews.json"));QVERIFY(history.open(QIODevice::WriteOnly));QCOMPARE(history.write(contents),contents.size());history.close();
        Catalog catalog(tmp.path());QVERIFY(!catalog.open());QVERIFY(!catalog.error().isEmpty());
        QVERIFY(history.open(QIODevice::ReadOnly));QCOMPARE(history.readAll(),contents);
    }
    void unreadableRecentHistoryIsPreserved() {
#ifdef Q_OS_UNIX
        if(geteuid()==0)QSKIP("Root bypasses Unix permissions");
        QTemporaryDir tmp;QFile history(tmp.filePath("recent-previews.json"));
        const QByteArray contents="[\"/art/prior.hdr\"]";
        QVERIFY(history.open(QIODevice::WriteOnly));QCOMPARE(history.write(contents),contents.size());history.close();
        QVERIFY(history.setPermissions(QFileDevice::WriteOwner));
        Catalog catalog(tmp.path());const bool opened=catalog.open();
        QVERIFY(history.setPermissions(QFileDevice::ReadOwner|QFileDevice::WriteOwner));
        QVERIFY(!opened);QVERIFY(!catalog.error().isEmpty());QVERIFY(history.open(QIODevice::ReadOnly));QCOMPARE(history.readAll(),contents);
#else
        QSKIP("Windows ACL fixture requires a restricted account");
#endif
    }
    void directoryChangesRollBackWhenPruningFails_data() {
        QTest::addColumn<bool>("exclude");
        QTest::newRow("remove-root")<<false;QTest::newRow("exclude-directory")<<true;
    }
    void directoryChangesRollBackWhenPruningFails() {
        QFETCH(bool,exclude);QTemporaryDir tmp;const auto root=tmp.filePath("library");QVERIFY(QDir().mkpath(root));
        Catalog catalog(tmp.filePath("data"));QVERIFY(catalog.open());catalog.addRoot(root);
        const auto entry=file(root+"/one.hdr");catalog.upsert({entry});catalog.setFavorites({entry},true);catalog.recordPreview(entry.path);
        const QString connection=QUuid::createUuid().toString();
        {auto db=QSqlDatabase::addDatabase("QSQLITE",connection);db.setDatabaseName(tmp.filePath("data/catalog.sqlite"));QVERIFY(db.open());QSqlQuery q(db);QVERIFY(q.exec("CREATE TRIGGER reject_prune BEFORE DELETE ON files BEGIN SELECT RAISE(ABORT,'prune failure'); END"));}
        QSqlDatabase::removeDatabase(connection);
        QSignalSpy changes(&catalog,&Catalog::changed),failures(&catalog,&Catalog::failure);
        if(exclude)catalog.setExclusions({root});else catalog.removeRoot(root);
        QCOMPARE(failures.size(),1);QCOMPARE(changes.size(),0);QCOMPARE(catalog.roots(),QStringList({normalizedPath(root)}));QVERIFY(catalog.exclusions().isEmpty());QCOMPARE(catalog.entries().size(),1);
        {auto db=QSqlDatabase::addDatabase("QSQLITE",connection);db.setDatabaseName(tmp.filePath("data/catalog.sqlite"));QVERIFY(db.open());QSqlQuery q(db);QVERIFY(q.exec("DROP TRIGGER reject_prune"));}
        QSqlDatabase::removeDatabase(connection);
        if(exclude)catalog.setExclusions({root});else catalog.removeRoot(root);
        QCOMPARE(changes.size(),1);QVERIFY(catalog.entries().isEmpty());
        QCOMPARE(catalog.roots().isEmpty(),!exclude);QCOMPARE(catalog.exclusions().isEmpty(),!exclude);
        QCOMPARE(catalog.recentPaths(),QStringList({entry.path}));QVERIFY(QFileInfo::exists(entry.path));
        catalog.upsert({entry});QVERIFY(catalog.entries().first().favorite);
    }
    void conditionalRefreshPreservesMetadataFavoritesAndBatchesSignals() {
        QTemporaryDir tmp;Catalog catalog(tmp.filePath("data"));QVERIFY(catalog.open());
        const auto one=file(tmp.filePath("one.hdr")),two=file(tmp.filePath("two.hdr"));catalog.upsert({one,two});catalog.decoded(decoded(one));catalog.decoded(decoded(two));
        const Entries expected=catalog.entries();QCOMPARE(expected.size(),2);
        catalog.setFavorites(expected,true); // Changed after the snapshot: never restore old favorite state.
        Entries refreshed=expected;refreshed[0].version+="-new";refreshed[0].size+=40;refreshed[0].modified=1234;refreshed[0].format="exr";refreshed[0].status="pending";refreshed[0].error.clear();
        refreshed[1].status="pending";refreshed[1].error="refresh requested";
        QSignalSpy changes(&catalog,&Catalog::changed);Entries applied;
        QVERIFY(catalog.refreshEntries(expected,refreshed,&applied));QCOMPARE(changes.size(),1);QCOMPARE(applied.size(),2);
        QCOMPARE(applied[0].version,refreshed[0].version);QCOMPARE(applied[0].width,0);QCOMPARE(applied[0].height,0);QCOMPARE(applied[0].channels,0);QVERIFY(applied[0].color.isEmpty());
        QCOMPARE(applied[0].size,refreshed[0].size);QCOMPARE(applied[0].modified,qint64(1234));QCOMPARE(applied[0].format,QString("exr"));
        QCOMPARE(applied[1].width,4096);QCOMPARE(applied[1].height,2048);QCOMPARE(applied[1].channels,3);QCOMPARE(applied[1].color,QString("linear Rec.709"));QCOMPARE(applied[1].error,QString("refresh requested"));
        for(const auto &e:applied)QVERIFY(e.favorite);
        Entries unavailable=applied;unavailable[0].status="missing";unavailable[1].status="offline";for(auto &e:unavailable)e.version.clear();
        const Entries previous=applied;QVERIFY(catalog.refreshEntries(previous,unavailable,&applied));QCOMPARE(changes.size(),2);
        QCOMPARE(applied[0].version,previous[0].version);QCOMPARE(applied[1].version,previous[1].version);QCOMPARE(applied[1].width,4096);QVERIFY(applied[1].favorite);
    }
    void conditionalRefreshSkipsStaleAndRemovedRows() {
        QTemporaryDir tmp;Catalog catalog(tmp.filePath("data"));QVERIFY(catalog.open());
        catalog.upsert({file(tmp.filePath("one.hdr")),file(tmp.filePath("two.hdr")),file(tmp.filePath("three.hdr"))});
        const Entries expected=catalog.entries();QCOMPARE(expected.size(),3);
        Entry newer=expected[0];newer.version+="-newer-scan";catalog.upsert({newer});QVERIFY(catalog.removeFiles({expected[1].path}));
        Entries refreshed=expected;for(int i=0;i<refreshed.size();++i){refreshed[i].version+="-refresh";refreshed[i].displayPath=tmp.filePath(QString("label-%1/result.hdr").arg(i));}
        QSignalSpy changes(&catalog,&Catalog::changed);Entries applied;
        QVERIFY(catalog.refreshEntries(expected,refreshed,&applied));QCOMPARE(changes.size(),1);QCOMPARE(applied.size(),1);QCOMPARE(applied[0].id,expected[2].id);
        QCOMPARE(catalog.entries().size(),2);QCOMPARE(catalog.displayPath(normalizedPath(refreshed[0].displayPath)),normalizedPath(refreshed[0].displayPath));
        // A skipped row must not create path labels either (check the persisted table).
        const QString connection=QUuid::createUuid().toString();
        {auto db=QSqlDatabase::addDatabase("QSQLITE",connection);db.setDatabaseName(tmp.filePath("data/catalog.sqlite"));QVERIFY(db.open());QSqlQuery q(db);QVERIFY(q.prepare("SELECT count(*) FROM path_labels WHERE path=?"));q.addBindValue(normalizedPath(refreshed[0].displayPath));QVERIFY(q.exec());QVERIFY(q.next());QCOMPARE(q.value(0).toInt(),0);}
        QSqlDatabase::removeDatabase(connection);
        QVERIFY(catalog.refreshEntries(expected,refreshed,&applied));QVERIFY(applied.isEmpty());QCOMPARE(changes.size(),1);
        auto invalid=refreshed;invalid[0].path+="-wrong";QVERIFY(!catalog.refreshEntries(expected,invalid,&applied));QVERIFY(applied.isEmpty());QCOMPARE(changes.size(),1);
        QVERIFY(!catalog.refreshEntries(expected,{},&applied));QVERIFY(applied.isEmpty());
    }
    void conditionalRefreshRollsBackWholeBatch() {
        QTemporaryDir tmp;const auto directory=tmp.filePath("data");Catalog catalog(directory);QVERIFY(catalog.open());
        catalog.upsert({file(tmp.filePath("one.hdr")),file(tmp.filePath("two.hdr"))});const Entries expected=catalog.entries();QCOMPARE(expected.size(),2);
        const QString connection=QUuid::createUuid().toString();
        {auto db=QSqlDatabase::addDatabase("QSQLITE",connection);db.setDatabaseName(directory+"/catalog.sqlite");QVERIFY(db.open());QSqlQuery q(db);QVERIFY(q.exec("CREATE TRIGGER reject_refresh BEFORE UPDATE ON files WHEN NEW.status='force_failure' BEGIN SELECT RAISE(ABORT,'test rollback'); END"));}
        QSqlDatabase::removeDatabase(connection);
        Entries refreshed=expected;for(auto &e:refreshed)e.version+="-refresh";refreshed[0].displayPath=tmp.filePath("new-label/renamed.hdr");refreshed[1].status="force_failure";
        QSignalSpy changes(&catalog,&Catalog::changed),failures(&catalog,&Catalog::failure);Entries applied=expected;
        QVERIFY(!catalog.refreshEntries(expected,refreshed,&applied));QVERIFY(applied.isEmpty());QCOMPARE(changes.size(),0);QCOMPARE(failures.size(),1);
        const auto actual=catalog.entries();QCOMPARE(actual.size(),expected.size());for(int i=0;i<actual.size();++i){QCOMPARE(actual[i].version,expected[i].version);QCOMPARE(actual[i].displayPath,expected[i].displayPath);}
        {auto db=QSqlDatabase::addDatabase("QSQLITE",connection);db.setDatabaseName(directory+"/catalog.sqlite");QVERIFY(db.open());QSqlQuery q(db);QVERIFY(q.prepare("SELECT count(*) FROM path_labels WHERE path=?"));q.addBindValue(normalizedPath(refreshed[0].displayPath));QVERIFY(q.exec());QVERIFY(q.next());QCOMPARE(q.value(0).toInt(),0);}
        QSqlDatabase::removeDatabase(connection);
    }
    void recentPreviewsPersistAndRemainWhenFileMissing() {
        QTemporaryDir tmp;QString first,second;
        {Catalog c(tmp.filePath("data"));QVERIFY(c.open());first=file(tmp.filePath("first.hdr")).path;second=file(tmp.filePath("second.exr")).path;
        c.recordPreview(first);c.recordPreview(second);c.recordPreview(first);QCOMPARE(c.recentPaths(),QStringList({first,second}));QVERIFY(QFile::remove(first));}
        {Catalog c(tmp.filePath("data"));QVERIFY(c.open());QCOMPARE(c.recentPaths(),QStringList({first,second}));c.clearRecent();QVERIFY(c.recentPaths().isEmpty());}
        {Catalog c(tmp.filePath("data"));QVERIFY(c.open());QVERIFY(c.recentPaths().isEmpty());}
    }
    void casePreservingPathsKeepIdentity() {
        QTemporaryDir tmp; const auto root=tmp.filePath("StudioHDR");
        const auto sub=root+"/SunSet"; QVERIFY(QDir().mkpath(sub));
        const auto source=sub+"/GoldenSky.HDR"; const auto entry=file(source);
        const auto key=normalizedPath(source); const auto display=displayPathForFile(source);
        QVERIFY(display.endsWith("/StudioHDR/SunSet/GoldenSky.HDR"));
        {Catalog c(tmp.filePath("data")); QVERIFY(c.open()); c.addRoot(normalizedPath(root));
        QCOMPARE(c.displayPath(normalizedPath(root)), displayPathForFile(root));
        c.upsert({entry}); c.setFavorites({entry},true); c.recordPreview(key);
        ScanService scan; connect(&scan,&ScanService::batch,&c,&Catalog::upsert); QSignalSpy done(&scan,&ScanService::finished);
        scan.start(c.roots(),{},c.entries()); QTRY_COMPARE(done.size(),1);
        QCOMPARE(c.entries().size(),1); QCOMPARE(c.entries().first().path,key);
        QCOMPARE(entryDisplayPath(c.entries().first()),display); QVERIFY(c.entries().first().favorite);
        QCOMPARE(c.displayPath(normalizedPath(sub)),displayPathForFile(sub));
        QCOMPARE(c.recentPaths(),QStringList({key}));
#ifdef Q_OS_WIN
        c.addRoot(root.toUpper()); QCOMPARE(c.roots().size(),1);
        c.recordPreview(source.toUpper()); QCOMPARE(c.recentPaths(),QStringList({key}));
#endif
        c.setStatus(key,"offline","fixture"); }
        QVERIFY(QFile::remove(source));
        {Catalog c(tmp.filePath("data")); QVERIFY(c.open()); QCOMPARE(c.entries().size(),1);
        QCOMPARE(entryDisplayPath(c.entries().first()),display); QVERIFY(c.entries().first().favorite);
        QCOMPARE(c.recentPaths(),QStringList({key}));}
    }
    void schemaMigrationBacksUpAndPreservesEntries() {
        QTemporaryDir tmp; const auto directory=tmp.filePath("data"); QVERIFY(QDir().mkpath(directory));
        const auto source=tmp.filePath("OldSky.HDR"); const auto e=file(source);
        const auto connection=QUuid::createUuid().toString();
        {auto db=QSqlDatabase::addDatabase("QSQLITE",connection); db.setDatabaseName(directory+"/catalog.sqlite"); QVERIFY(db.open());
        QSqlQuery q(db); QVERIFY(q.exec("PRAGMA journal_mode=WAL"));
        QVERIFY(q.exec("CREATE TABLE files(id INTEGER PRIMARY KEY,path TEXT UNIQUE NOT NULL,version TEXT,size INTEGER,modified INTEGER,format TEXT,width INTEGER DEFAULT 0,height INTEGER DEFAULT 0,channels INTEGER DEFAULT 0,color TEXT DEFAULT '',status TEXT DEFAULT 'pending',error TEXT DEFAULT '',favorite INTEGER DEFAULT 0)"));
        q.prepare("INSERT INTO files(path,version,favorite) VALUES(?,?,1)"); q.addBindValue(e.path); q.addBindValue(e.version); QVERIFY(q.exec());
        QVERIFY(q.exec("PRAGMA user_version=1")); }
        QSqlDatabase::removeDatabase(connection);
        Catalog c(directory); QVERIFY2(c.open(),qPrintable(c.error())); QCOMPARE(c.entries().size(),1); QVERIFY(c.entries().first().favorite);
        QCOMPARE(entryDisplayPath(c.entries().first()),e.path);
        const auto backups=QDir(directory).entryList({"catalog-before-v2-*.sqlite"},QDir::Files); QCOMPARE(backups.size(),1);
        {auto db=QSqlDatabase::addDatabase("QSQLITE",connection); db.setDatabaseName(directory+"/"+backups.first()); QVERIFY(db.open());
        QSqlQuery q(db); QVERIFY(q.exec("PRAGMA user_version")); QVERIFY(q.next()); QCOMPARE(q.value(0).toInt(),1);
        QVERIFY(q.exec("SELECT path,favorite FROM files")); QVERIFY(q.next()); QCOMPARE(q.value(0).toString(),e.path); QVERIFY(q.value(1).toBool());}
        QSqlDatabase::removeDatabase(connection);
    }
    void removeFilesBatchesAndPreservesUserHistory() {
        QTemporaryDir tmp; const auto directory=tmp.filePath("data");
        const auto first=file(tmp.filePath("first.hdr")), second=file(tmp.filePath("second.hdr"));
        const auto untouched=file(tmp.filePath("untouched.hdr"));
        QByteArray favoritesBefore,recentBefore;
        {
            Catalog c(directory); QVERIFY(c.open()); c.upsert({first,second,untouched});
            c.decoded(decoded(first)); c.setFavorites({first},true); c.recordPreview(first.path);
            QFile favorites(directory+"/favorites.json"),recent(directory+"/recent-previews.json");
            QVERIFY(favorites.open(QIODevice::ReadOnly)); QVERIFY(recent.open(QIODevice::ReadOnly));
            favoritesBefore=favorites.readAll(); recentBefore=recent.readAll(); favorites.close(); recent.close();
            QSignalSpy changes(&c,&Catalog::changed),failures(&c,&Catalog::failure);
            QVERIFY(c.removeFiles({first.path,second.path,first.path})); QCOMPARE(changes.size(),1);
            QCOMPARE(c.entries().size(),1); QCOMPARE(c.entries().first().path,untouched.path);
            QVERIFY(c.removeFiles({})); QCOMPARE(changes.size(),1); QVERIFY(failures.isEmpty());
            QCOMPARE(c.recentPaths(),QStringList({first.path}));
            QVERIFY(favorites.open(QIODevice::ReadOnly)); QVERIFY(recent.open(QIODevice::ReadOnly));
            QCOMPARE(favorites.readAll(),favoritesBefore); QCOMPARE(recent.readAll(),recentBefore);
            QVERIFY(QFileInfo::exists(first.path)); QVERIFY(QFileInfo::exists(second.path));
        }
        {
            Catalog c(directory); QVERIFY(c.open()); QCOMPARE(c.entries().size(),1);
            QCOMPARE(c.recentPaths(),QStringList({first.path}));
            c.upsert({first,second}); const auto restored=c.entries(); QCOMPARE(restored.size(),3);
            bool found=false;
            for(const auto &entry:restored) if(entry.path==first.path) {
                found=true; QVERIFY(entry.favorite); QCOMPARE(entry.width,0); QCOMPARE(entry.height,0);
                QCOMPARE(entry.channels,0); QCOMPARE(entry.status,"pending"); QVERIFY(entry.error.isEmpty());
            }
            QVERIFY(found); QSignalSpy changes(&c,&Catalog::changed);
            c.removeFile(first.path); QCOMPARE(changes.size(),1); QCOMPARE(c.entries().size(),2);
        }
    }
    void removeFilesRollsBackWholeBatchOnFailure() {
        QTemporaryDir tmp; const auto directory=tmp.filePath("data");
        Catalog c(directory); QVERIFY(c.open()); const auto first=file(tmp.filePath("first.hdr")),second=file(tmp.filePath("second.hdr"));
        c.upsert({first,second}); const auto connection=QUuid::createUuid().toString();
        {
            auto db=QSqlDatabase::addDatabase("QSQLITE",connection); db.setDatabaseName(directory+"/catalog.sqlite"); QVERIFY(db.open());
            QSqlQuery query(db); QVERIFY(query.exec("CREATE TRIGGER prevent_second BEFORE DELETE ON files WHEN OLD.path LIKE '%/second.hdr' BEGIN SELECT RAISE(ABORT,'test deletion blocked'); END"));
        }
        QSqlDatabase::removeDatabase(connection);
        QSignalSpy changes(&c,&Catalog::changed),failures(&c,&Catalog::failure);
        QVERIFY(!c.removeFiles({first.path,second.path})); QCOMPARE(changes.size(),0); QCOMPARE(failures.size(),1);
        QVERIFY(!c.error().isEmpty()); QCOMPARE(c.entries().size(),2);
        QVERIFY(QFileInfo::exists(first.path)); QVERIFY(QFileInfo::exists(second.path));
    }
    void incrementalState() {
        QTemporaryDir tmp; Catalog catalog(tmp.filePath("data")); QVERIFY(catalog.open());
        auto e=file(tmp.filePath("a.hdr")); catalog.upsert({e}); catalog.decoded(decoded(e)); catalog.setFavorites({e},true);
        catalog.upsert({e}); auto actual=catalog.entries().first();
        QCOMPARE(actual.width,4096); QCOMPARE(actual.status,"ready"); QVERIFY(actual.favorite);
        auto error=decoded(e); error.code="corrupt"; error.error="fixture corrupt"; catalog.decoded(error); catalog.upsert({e});
        actual=catalog.entries().first(); QCOMPARE(actual.status,"corrupt"); QCOMPARE(actual.error,"fixture corrupt");
        e.version+="modified"; catalog.upsert({e}); actual=catalog.entries().first();
        QCOMPARE(actual.width,0); QCOMPARE(actual.status,"pending"); QVERIFY(actual.error.isEmpty()); QVERIFY(actual.favorite);
        catalog.decoded(error); QCOMPARE(catalog.entries().first().status,"pending");
    }
    void offlineReconnect() {
        QTemporaryDir tmp; const auto root=tmp.filePath("media"); QVERIFY(QDir().mkpath(root));
        Catalog catalog(tmp.filePath("data")); QVERIFY(catalog.open()); catalog.addRoot(root);
        auto e=file(root+"/a.hdr"); catalog.upsert({e}); catalog.decoded(decoded(e)); catalog.setFavorites({e},true);
        QVERIFY(QDir().rename(root,root+"-offline"));
        ScanService scan; connect(&scan,&ScanService::unavailableBatch,&catalog,&Catalog::setStatuses);
        connect(&scan,&ScanService::batch,&catalog,&Catalog::upsert); QSignalSpy done(&scan,&ScanService::finished);
        scan.start(catalog.roots(),{},catalog.entries()); QTRY_COMPARE(done.size(),1);
        QCOMPARE(catalog.entries().first().status,"offline"); QVERIFY(catalog.entries().first().favorite);
        QVERIFY(QDir().rename(root+"-offline",root)); scan.start(catalog.roots(),{},catalog.entries()); QTRY_COMPARE(done.size(),2);
        QVERIFY(catalog.entries().first().favorite); QCOMPARE(catalog.entries().first().width,4096);
        QVERIFY(catalog.entries().first().status!="offline");
    }
    void canceledScanKeepsCompleted() {
        QTemporaryDir tmp; for(int i=0;i<130;++i) QVERIFY(!file(tmp.filePath(QString::number(i)+".hdr")).path.isEmpty());
        ScanService scan; Entries found; Entry missing; missing.path=tmp.filePath("missing.hdr");
        connect(&scan,&ScanService::batch,&scan,[&](const Entries &batch){ found+=batch; });
        connect(&scan,&ScanService::batch,&scan,[&](const Entries &){scan.cancel();},Qt::DirectConnection);
        QSignalSpy done(&scan,&ScanService::finished), unavailable(&scan,&ScanService::unavailableBatch);
        QSignalSpy directories(&scan,&ScanService::unavailableDirectories);
        // The queue visits this unavailable root before the readable one. Canceling
        // after the first batch must suppress even already-detected directory loss.
        scan.start({tmp.path(),tmp.filePath("offline")},{},{missing}); QTRY_COMPARE(done.size(),1);
        QCOMPARE(done.first().first().toBool(),true); QCOMPARE(found.size(),64); QVERIFY(unavailable.isEmpty()); QVERIFY(directories.isEmpty());
    }
    void overlapExclusionAndUnmanagedKnown() {
        QTemporaryDir tmp; QVERIFY(QDir().mkpath(tmp.filePath("sub/skip")));
        const auto a=file(tmp.filePath("a.HDR")); const auto b=file(tmp.filePath("sub/b.exr"));
        file(tmp.filePath("sub/skip/c.hdr"));
        Entry unrelated; unrelated.path=normalizedPath(tmp.path()+"-other/missing.hdr");
        ScanService scan; Entries found; connect(&scan,&ScanService::batch,&scan,[&](const Entries &batch){found+=batch;});
        QSignalSpy done(&scan,&ScanService::finished), unavailable(&scan,&ScanService::unavailableBatch);
        scan.start({tmp.path(),tmp.filePath("sub")},{tmp.filePath("sub/skip")},{unrelated}); QTRY_COMPARE(done.size(),1);
        QCOMPARE(found.size(),2); QSet<QString> paths; for(const auto &e:found) paths.insert(e.path);
        QVERIFY(paths.contains(a.path)); QVERIFY(paths.contains(b.path)); QVERIFY(unavailable.isEmpty());
    }
    void unavailableDirectoriesRespectSelectedScopeAndExclusions() {
        QTemporaryDir tmp;
        const auto selected=normalizedPath(tmp.path())+"/selected",excluded=selected+"/excluded",other=normalizedPath(tmp.path())+"/other";
        QVERIFY(QDir().mkpath(excluded)); QVERIFY(QDir().mkpath(other));
        const auto selectedEntry=file(selected+"/one.hdr"),excludedEntry=file(excluded+"/two.hdr"),otherEntry=file(other+"/three.hdr");
        QVERIFY(QDir().rename(selected,selected+"-offline")); QVERIFY(QDir().rename(other,other+"-offline"));
        ScanService scan; QSignalSpy done(&scan,&ScanService::finished),directories(&scan,&ScanService::unavailableDirectories);
        scan.start({selected},{excluded},{selectedEntry,excludedEntry,otherEntry}); QTRY_COMPARE(done.size(),1);
        QCOMPARE(directories.size(),1); QCOMPARE(directories.first().first().toStringList(),QStringList({normalizedPath(selected)}));
        directories.clear();
        scan.start({excluded},{excluded},{excludedEntry}); QTRY_COMPARE(done.size(),2); QVERIFY(directories.isEmpty());
    }
    void deletedSubdirectoriesReportedWithoutRetiringReadableParents() {
        QTemporaryDir tmp; const auto root=normalizedPath(tmp.path())+"/library",lost=root+"/lost/nested",excluded=root+"/excluded";
        QVERIFY(QDir().mkpath(lost)); QVERIFY(QDir().mkpath(excluded));
        const auto child=file(lost+"/child.hdr"),missing=file(root+"/missing.hdr"),ignored=file(excluded+"/ignored.hdr"),live=file(root+"/live.hdr");
        QVERIFY(QDir().rename(root+"/lost",tmp.filePath("detached"))); QVERIFY(QFile::remove(missing.path));
        QVERIFY(QDir().rename(excluded,tmp.filePath("ignored")));
        ScanService scan; QSignalSpy done(&scan,&ScanService::finished),directories(&scan,&ScanService::unavailableDirectories),states(&scan,&ScanService::unavailableBatch);
        scan.start({root},{excluded},{child,missing,ignored,live}); QTRY_COMPARE(done.size(),1);
        QCOMPARE(directories.size(),1); QCOMPARE(directories.first().first().toStringList(),QStringList({normalizedPath(lost)}));
        QCOMPARE(states.size(),1); QCOMPARE(states.first().at(1).toString(),QString("missing"));
        const auto missingPaths=states.first().first().toStringList(); QVERIFY(missingPaths.contains(child.path)); QVERIFY(missingPaths.contains(missing.path)); QVERIFY(!missingPaths.contains(ignored.path));
        directories.clear();
        scan.start({root},{excluded},{missing,live}); QTRY_COMPARE(done.size(),2); QVERIFY(directories.isEmpty());
    }
    void directoryLinksAreNotTraversed() {
        QTemporaryDir tmp;
        const auto root=tmp.filePath("library"), external=tmp.filePath("external"), alias=root+"/alias";
        QVERIFY(QDir().mkpath(root)); QVERIFY(QDir().mkpath(external));
        const auto expected=file(root+"/local.hdr"); file(external+"/outside.hdr");
#ifdef Q_OS_WIN
        QProcess mklink;
        mklink.start("cmd.exe",{"/c","mklink","/J",QDir::toNativeSeparators(alias),QDir::toNativeSeparators(external)});
        if(!mklink.waitForFinished(10000) || mklink.exitCode()!=0) QSKIP("Cannot create a directory junction in this environment");
        QVERIFY(QFileInfo(alias).isJunction());
#else
        QVERIFY(QFile::link(external,alias));
        QVERIFY(QFileInfo(alias).isSymLink());
#endif
        ScanService scan; Entries found;
        connect(&scan,&ScanService::batch,&scan,[&](const Entries &batch){found+=batch;});
        QSignalSpy done(&scan,&ScanService::finished);
        scan.start({root},{},{}); QTRY_COMPARE(done.size(),1);
        QCOMPARE(found.size(),1); QCOMPARE(found.first().path,expected.path);
    }
    void inaccessibleSubdirectoryRetainsRecords() {
#ifdef Q_OS_UNIX
        if(geteuid()==0) QSKIP("Root bypasses Unix permissions");
        QTemporaryDir tmp; const auto root=tmp.filePath("restricted"); QVERIFY(QDir().mkpath(root));
        auto e=file(root+"/a.hdr"); QVERIFY(QFile::setPermissions(root,QFileDevice::WriteOwner));
        ScanService scan; QSignalSpy done(&scan,&ScanService::finished), unavailable(&scan,&ScanService::unavailableBatch);
        QSignalSpy directories(&scan,&ScanService::unavailableDirectories);
        scan.start({tmp.path()},{},{e}); QTRY_COMPARE(done.size(),1);
        // Restore access before assertions so fixture cleanup always succeeds.
        QVERIFY(QFile::setPermissions(root,QFileDevice::ReadOwner|QFileDevice::WriteOwner|QFileDevice::ExeOwner));
        QCOMPARE(unavailable.size(),1); QCOMPARE(unavailable.first().at(1).toString(),"offline");
        QCOMPARE(directories.size(),1); QCOMPARE(directories.first().first().toStringList(),QStringList({normalizedPath(root)}));
#else
        QSKIP("Windows ACL permission regression requires a dedicated restricted directory fixture");
#endif
    }
    void batchedUpdatesAndTenThousandIndex() {
        QTemporaryDir tmp; Catalog catalog(tmp.filePath("data")); QVERIFY(catalog.open());
        Entries entries; QStringList paths;
        for(int i=0;i<10000;++i) { Entry e; e.path=tmp.filePath(QString::number(i)+".hdr"); e.version="v1"; e.size=i; e.format="hdr"; entries<<e; paths<<e.path; }
        QSignalSpy changes(&catalog,&Catalog::changed), failure(&catalog,&Catalog::failure);
        QElapsedTimer timer; timer.start(); catalog.upsert(entries); const auto insertion=timer.elapsed();
        QCOMPARE(changes.size(),1); catalog.setStatuses(paths,"offline","offline fixture"); QCOMPARE(changes.size(),2);
        catalog.setFavorites(entries.mid(0,3),true); QCOMPARE(changes.size(),3);
        timer.restart(); const auto result=catalog.entries(); const auto query=timer.elapsed();
        QCOMPARE(result.size(),10000); int favoriteCount=0;
        for(const auto &e:result) { QCOMPARE(e.status,"offline"); if(e.favorite)++favoriteCount; }
        QCOMPARE(favoriteCount,3); QVERIFY(failure.isEmpty());
        qInfo()<<"10,000 synthetic records: insert ms"<<insertion<<"read ms"<<query;
    }
};
QTEST_GUILESS_MAIN(CatalogTests)
#include "test_catalog.moc"
