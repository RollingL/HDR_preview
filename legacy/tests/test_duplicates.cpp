#include "duplicates.h"
#include <QtTest>
#include <QTemporaryDir>
#include <QFile>
#include <QDir>
#ifdef Q_OS_WIN
#include <windows.h>
#else
#include <unistd.h>
#endif
using namespace hdr;
class DuplicateTests final : public QObject {
    Q_OBJECT
    static Entry write(const QString &path, const QByteArray &bytes) {
        QDir().mkpath(QFileInfo(path).absolutePath()); QFile f(path);
        if (!f.open(QIODevice::WriteOnly) || f.write(bytes) != bytes.size()) return {};
        f.close(); Entry e; e.path = normalizedPath(path); e.displayPath = displayPathForFile(path);
        e.size = bytes.size(); e.version = fileVersion(e.path); return e;
    }
    static bool link(const QString &source, const QString &target) {
#ifdef Q_OS_WIN
        return CreateHardLinkW(reinterpret_cast<LPCWSTR>(target.utf16()), reinterpret_cast<LPCWSTR>(source.utf16()), nullptr);
#else
        return ::link(QFile::encodeName(source).constData(), QFile::encodeName(target).constData()) == 0;
#endif
    }
private slots:
    void contentNotNames() {
        QTemporaryDir t; const auto a = write(t.filePath("a/same.hdr"), "AAAA"), b = write(t.filePath("b/same.hdr"), "BBBB"),
            c = write(t.filePath("different.exr"), "AAAA"), d = write(t.filePath("unique.hdr"), "LONGER");
        auto r = findDuplicates({a,b,c,d,a}); QCOMPARE(r.groups.size(), 1); QCOMPARE(r.groups[0].members.size(), 2);
        QCOMPARE(r.groups[0].reclaimableBytes, 4); QVERIFY(r.issues.isEmpty()); QVERIFY(!r.cancelled);
        QVERIFY(!r.groups[0].hash.isEmpty());
    }
    void cancellationAndChangedDuringRead() {
        QTemporaryDir t; auto a = write(t.filePath("a.hdr"), QByteArray(2*1024*1024,'a')), b = write(t.filePath("b.hdr"), QByteArray(2*1024*1024,'a'));
        auto cancel = std::make_shared<std::atomic_bool>(true);
        auto r = findDuplicates({a,b}, cancel); QVERIFY(r.cancelled); QVERIFY(r.groups.isEmpty());
        cancel->store(false); bool changed = false;
        r = findDuplicates({a,b}, cancel, [&](qint64,qint64,const QString &path){ if(path == b.path && !changed) { write(b.path, "CHANGED"); changed = true; }});
        QVERIFY(r.groups.isEmpty()); QCOMPARE(r.issues.size(), 1);
    }
    void hardLinksNeverClaimSpaceOrTrash() {
        QTemporaryDir t; auto a = write(t.filePath("a.hdr"), "AAAA"); const auto other = t.filePath("link.hdr");
        QVERIFY(link(a.path, other)); a.version = fileVersion(a.path);
        Entry b = a; b.path = normalizedPath(other); b.version = fileVersion(b.path);
        auto r = findDuplicates({a,b}); QCOMPARE(r.groups.size(),1); QCOMPARE(r.groups[0].reclaimableBytes,0);
        QVERIFY(r.groups[0].members[0].hardLink); QVERIFY(r.groups[0].members[1].hardLink);
        int calls = 0; const auto cleaned = verifyAndTrashDuplicateGroup(r.groups[0], a.path, {b.path}, {}, [&](const QString&,QString*){++calls;return true;});
        QVERIFY(!cleaned.error.isEmpty()); QCOMPARE(calls,0);
        const auto c = write(t.filePath("copy.hdr"), "AAAA"); r = findDuplicates({a,b,c}); QCOMPARE(r.groups[0].reclaimableBytes,4);
    }
    void revalidateWholeGroupAndProtectKeeper() {
        QTemporaryDir t; auto a=write(t.filePath("a.hdr"),"AAAA"),b=write(t.filePath("b.hdr"),"AAAA"),c=write(t.filePath("c.hdr"),"AAAA");
        auto g=findDuplicates({a,b,c}).groups[0]; int calls=0; auto trash=[&](const QString&,QString*){++calls;return true;};
        QVERIFY(!verifyAndTrashDuplicateGroup(g,a.path,{a.path,b.path},{},trash).error.isEmpty());
        write(c.path,"BBBB"); QVERIFY(!verifyAndTrashDuplicateGroup(g,a.path,{b.path},{},trash).error.isEmpty()); QCOMPARE(calls,0);
        QVERIFY(QFileInfo::exists(a.path)); QVERIFY(QFileInfo::exists(b.path));
    }
    void partialFailureAndKeeperChangeStopsRemaining() {
        QTemporaryDir t; auto a=write(t.filePath("a.hdr"),"AAAA"),b=write(t.filePath("b.hdr"),"AAAA"),c=write(t.filePath("c.hdr"),"AAAA");
        auto g=findDuplicates({a,b,c}).groups[0]; int calls=0;
        auto r=verifyAndTrashDuplicateGroup(g,a.path,{b.path,c.path},{},[&](const QString &p,QString *error){
            ++calls; if(p==b.path){*error="denied";return false;} return QFile::rename(p,p+".test-recycle"); });
        QCOMPARE(calls,2); QCOMPARE(r.items.size(),2); QVERIFY(!r.items[0].success); QVERIFY(r.items[1].success); QVERIFY(QFileInfo::exists(a.path));
        c=write(c.path,"AAAA"); g=findDuplicates({a,b,c}).groups[0]; calls=0;
        r=verifyAndTrashDuplicateGroup(g,a.path,{b.path,c.path},{},[&](const QString &p,QString*){++calls; write(a.path,"BBBB"); return QFile::rename(p,p+".test-recycle");});
        QCOMPARE(calls,1); QCOMPARE(r.items.size(),2); QVERIFY(r.items[0].success); QVERIFY(!r.items[1].success); QVERIFY(QFileInfo::exists(c.path));
    }
    void contentVerificationDoesNotTrustSnapshotVersion() {
        QTemporaryDir t; auto a=write(t.filePath("a.hdr"),"AAAA"),b=write(t.filePath("b.hdr"),"AAAA");
        auto g=findDuplicates({a,b}).groups[0]; b=write(b.path,"BBBB");
        for(auto &m:g.members)if(m.entry.path==b.path)m.entry.version=b.version;
        int calls=0; const auto r=verifyAndTrashDuplicateGroup(g,a.path,{b.path},{},[&](const QString&,QString*){++calls;return true;});
        QCOMPARE(calls,0); QVERIFY(!r.error.isEmpty()); QVERIFY(QFileInfo::exists(a.path)); QVERIFY(QFileInfo::exists(b.path));
    }
    void cancellationFromProgressAndBeforeCleanup() {
        QTemporaryDir t; auto a=write(t.filePath("a.hdr"),"AAAA"),b=write(t.filePath("b.hdr"),"AAAA");
        const auto g=findDuplicates({a,b}).groups[0]; const auto cancel=std::make_shared<std::atomic_bool>(false);
        auto scan=findDuplicates({a,b},cancel,[&](qint64,qint64,const QString&){cancel->store(true);});
        QVERIFY(scan.cancelled); QVERIFY(scan.groups.isEmpty()); int calls=0;
        const auto r=verifyAndTrashDuplicateGroup(g,a.path,{b.path},cancel,[&](const QString&,QString*){++calls;return true;});
        QCOMPARE(calls,0); QVERIFY(r.cancelled); QVERIFY(!r.error.isEmpty());
    }
    void cancellationDuringCleanupPreservesRemaining() {
        QTemporaryDir t; auto a=write(t.filePath("a.hdr"),"AAAA"),b=write(t.filePath("b.hdr"),"AAAA"),c=write(t.filePath("c.hdr"),"AAAA");
        const auto g=findDuplicates({a,b,c}).groups[0]; const auto cancel=std::make_shared<std::atomic_bool>(false); int calls=0;
        const auto r=verifyAndTrashDuplicateGroup(g,a.path,{b.path,c.path},cancel,[&](const QString &p,QString*){
            ++calls; cancel->store(true); return QFile::rename(p,p+".test-recycle"); });
        QCOMPARE(calls,1); QVERIFY(r.cancelled); QCOMPARE(r.items.size(),2); QVERIFY(r.items[0].success); QVERIFY(!r.items[1].success);
        QVERIFY(QFileInfo::exists(a.path)); QVERIFY(QFileInfo::exists(c.path));
    }
    void missingAndUnknownIdentityRejected() {
        QTemporaryDir t; auto a=write(t.filePath("a.hdr"),"AAAA"),b=write(t.filePath("b.hdr"),"AAAA");
        auto g=findDuplicates({a,b}).groups[0]; QVERIFY(QFile::rename(a.path,a.path+".away")); int calls=0;
        auto r=verifyAndTrashDuplicateGroup(g,a.path,{b.path},{},[&](const QString&,QString*){++calls;return true;});
        QCOMPARE(calls,0); QVERIFY(!r.error.isEmpty()); QVERIFY(QFileInfo::exists(b.path));
        auto scan=findDuplicates({a,b}); QVERIFY(scan.groups.isEmpty()); QCOMPARE(scan.issues.size(),1);
    }
};
QTEST_GUILESS_MAIN(DuplicateTests)
#include "test_duplicates.moc"
