#include "reset_store.h"
#include "cache_store.h"
#include <QtTest>
#include <QTemporaryDir>
#include <QDir>
#include <QFile>
#include <QProcess>
#ifdef Q_OS_UNIX
#include <unistd.h>
#endif
using namespace hdr;
class ResetStoreTests final:public QObject {
    Q_OBJECT
    static bool write(const QString &path){if(!QDir().mkpath(QFileInfo(path).absolutePath()))return false;QFile f(path);return f.open(QIODevice::WriteOnly)&&f.write("temporary fixture")==17;}
private slots:
    void clearsOnlyOwnedFilesAndIsIdempotent(){
        QTemporaryDir tmp;const auto data=tmp.filePath("data"),custom=tmp.filePath("custom/HDRShelf-cache-v1");QVERIFY(QDir().mkpath(data));
        const auto standard=data+"/HDRShelf-cache-v1";QVERIFY(CacheStore::prepare(standard));QVERIFY(CacheStore::prepare(custom));
        const QString hash=QString(64,'a')+".png";
        QStringList removed;for(const auto *name:{"catalog.sqlite","catalog.sqlite-wal","catalog.sqlite-shm","catalog.sqlite-journal","favorites.json","recent-previews.json","logs/session.log","logs/session.log.1","catalog-before-v2-12345678-1234-1234-1234-123456789abc.sqlite"})removed<<data+"/"+name;
        removed<<data+"/thumbnails/"+hash;
        for(const auto &root:{standard,custom})removed<<CacheStore::thumbnails(root)+"/"+hash<<CacheStore::work(root)+"/job-ABC123/decoded.rgba";
        for(const auto &path:removed)QVERIFY(write(path));
        const QStringList preserved={data+"/source.hdr",data+"/instance.lock",data+"/unknown.sqlite",data+"/catalog-before-v2-user-backup.sqlite",data+"/logs/user.txt",data+"/thumbnails/user.png",CacheStore::thumbnails(custom)+"/user.hdr",CacheStore::work(custom)+"/user-directory/source.exr"};
        for(const auto &path:preserved)QVERIFY(write(path));
        QString error;QVERIFY2(ResetStore::clear(data,{custom,standard,custom},&error),qPrintable(error));QVERIFY(error.isEmpty());
        for(const auto &path:removed)QVERIFY2(!QFileInfo::exists(path),qPrintable(path));for(const auto &path:preserved)QVERIFY2(QFileInfo::exists(path),qPrintable(path));
        QVERIFY(ResetStore::clear(data,{custom},&error));for(const auto &path:preserved)QVERIFY(QFileInfo::exists(path));
    }
    void preflightRejectsUnsafeTargetsBeforeDeleting(){
        QTemporaryDir tmp;const auto data=tmp.filePath("data");QVERIFY(write(data+"/favorites.json"));QVERIFY(QDir().mkpath(data+"/catalog.sqlite"));
        QString error;QVERIFY(!ResetStore::clear(data,{},&error));QVERIFY(!error.isEmpty());QVERIFY(QFileInfo::exists(data+"/favorites.json"));
        QVERIFY(!ResetStore::clear("relative/data",{},&error));QVERIFY(!ResetStore::clear(QDir::rootPath(),{},&error));
        QVERIFY(QDir().rmdir(data+"/catalog.sqlite"));const auto unmarked=tmp.filePath("external/HDRShelf-cache-v1");QVERIFY(write(unmarked+"/source.hdr"));
        QVERIFY(!ResetStore::clear(data,{unmarked},&error));QVERIFY(QFileInfo::exists(unmarked+"/source.hdr"));QVERIFY(QFileInfo::exists(data+"/favorites.json"));
        QVERIFY(!ResetStore::clear(data,{tmp.filePath("offline/missing/HDRShelf-cache-v1")},&error));QVERIFY(QFileInfo::exists(data+"/favorites.json"));
        QVERIFY(QDir().mkpath(tmp.filePath("online")));QVERIFY(ResetStore::clear(data,{tmp.filePath("online/HDRShelf-cache-v1")},&error));
    }
    void refusesDirectoryLinksAndPreservesTarget(){
        QTemporaryDir tmp;const auto data=tmp.filePath("data"),target=tmp.filePath("outside");QVERIFY(write(data+"/favorites.json"));QVERIFY(write(target+"/session.log"));
        const auto alias=data+"/logs";
#ifdef Q_OS_UNIX
        QVERIFY(::symlink(QFile::encodeName(target).constData(),QFile::encodeName(alias).constData())==0);
#elif defined(Q_OS_WIN)
        QProcess create;create.start("cmd.exe",{"/c","mklink","/J",QDir::toNativeSeparators(alias),QDir::toNativeSeparators(target)});QVERIFY(create.waitForFinished());QVERIFY2(create.exitCode()==0,qPrintable(QString::fromLocal8Bit(create.readAllStandardError())));
#else
        QSKIP("No directory-link fixture on this platform");
#endif
        QString error;QVERIFY(!ResetStore::clear(data,{},&error));QVERIFY(!ResetStore::clear(alias,{},&error));QVERIFY(QFileInfo::exists(target+"/session.log"));QVERIFY(QFileInfo::exists(data+"/favorites.json"));
#ifdef Q_OS_WIN
        QProcess remove;remove.start("cmd.exe",{"/c","rmdir",QDir::toNativeSeparators(alias)});QVERIFY(remove.waitForFinished());QCOMPARE(remove.exitCode(),0);
#else
        QVERIFY(QFile::remove(alias));
#endif
    }
    void refusesKnownFileSymlink(){
#ifdef Q_OS_UNIX
        QTemporaryDir tmp;const auto data=tmp.filePath("data"),target=tmp.filePath("source.hdr");QVERIFY(QDir().mkpath(data));QVERIFY(write(target));
        QVERIFY(::symlink(QFile::encodeName(target).constData(),QFile::encodeName(data+"/catalog.sqlite").constData())==0);
        QString error;QVERIFY(!ResetStore::clear(data,{},&error));QVERIFY(QFileInfo::exists(target));QVERIFY(QFileInfo(data+"/catalog.sqlite").isSymLink());
#else
        QSKIP("File symlink fixture requires Unix; Windows junction case is tested separately");
#endif
    }
    void reportsPartialFailureWithoutClaimingSuccess(){
#ifdef Q_OS_UNIX
        if(::geteuid()==0)QSKIP("Root bypasses directory permissions");
        QTemporaryDir tmp;const auto data=tmp.filePath("data"),cache=tmp.filePath("cache/HDRShelf-cache-v1");QVERIFY(write(data+"/favorites.json"));QVERIFY(CacheStore::prepare(cache));const auto thumbnail=CacheStore::thumbnails(cache)+"/"+QString(64,'b')+".png";QVERIFY(write(thumbnail));
        const auto permissions=QFileInfo(data).permissions();QVERIFY(QFile::setPermissions(data,QFileDevice::ReadOwner|QFileDevice::ExeOwner));
        QString error;const bool result=ResetStore::clear(data,{cache},&error);const bool restored=QFile::setPermissions(data,permissions);QVERIFY(restored);
        QVERIFY(!result);QVERIFY(error.contains("未完成"));QVERIFY(QFileInfo::exists(data+"/favorites.json"));QVERIFY(!QFileInfo::exists(thumbnail));
#else
        QSKIP("Partial I/O failure fixture uses Unix directory write permissions");
#endif
    }
};
QTEST_GUILESS_MAIN(ResetStoreTests)
#include "test_reset_store.moc"
