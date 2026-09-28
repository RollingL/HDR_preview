#include "catalog.h"
#include "scan.h"
#include <QtTest>
#include <QTemporaryDir>
#include <QFile>
#include <QDir>
#include <QElapsedTimer>
#include <QProcess>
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
    void recentPreviewsPersistAndRemainWhenFileMissing() {
        QTemporaryDir tmp;QString first,second;
        {Catalog c(tmp.filePath("data"));QVERIFY(c.open());first=file(tmp.filePath("first.hdr")).path;second=file(tmp.filePath("second.exr")).path;
        c.recordPreview(first);c.recordPreview(second);c.recordPreview(first);QCOMPARE(c.recentPaths(),QStringList({first,second}));QVERIFY(QFile::remove(first));}
        {Catalog c(tmp.filePath("data"));QVERIFY(c.open());QCOMPARE(c.recentPaths(),QStringList({first,second}));c.clearRecent();QVERIFY(c.recentPaths().isEmpty());}
        {Catalog c(tmp.filePath("data"));QVERIFY(c.open());QVERIFY(c.recentPaths().isEmpty());}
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
        scan.start({tmp.path()},{},{missing}); QTRY_COMPARE(done.size(),1);
        QCOMPARE(done.first().first().toBool(),true); QCOMPARE(found.size(),64); QVERIFY(unavailable.isEmpty());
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
        scan.start({tmp.path()},{},{e}); QTRY_COMPARE(done.size(),1);
        // Restore access before assertions so fixture cleanup always succeeds.
        QVERIFY(QFile::setPermissions(root,QFileDevice::ReadOwner|QFileDevice::WriteOwner|QFileDevice::ExeOwner));
        QCOMPARE(unavailable.size(),1); QCOMPARE(unavailable.first().at(1).toString(),"offline");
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
