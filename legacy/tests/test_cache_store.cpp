#include "cache_store.h"
#include <QtTest>
#include <QTemporaryDir>
#include <QSettings>
#include <QFile>
#include <QDir>
#include <QProcess>
#include <QLockFile>
#include <QSysInfo>
#ifdef Q_OS_UNIX
#include <unistd.h>
#endif
using namespace hdr;
class CacheStoreTests final:public QObject {
    Q_OBJECT
    static bool write(const QString &path,const QByteArray &text="keep") {
        QFile file(path);return file.open(QIODevice::WriteOnly)&&file.write(text)==text.size();
    }
private slots:
    void trimmingReclaimsOnlyAbandonedTrackedJobs() {
        QTemporaryDir tmp;const auto root=tmp.filePath("HDRShelf-cache-v1");QVERIFY(CacheStore::prepare(root));
        const auto work=CacheStore::work(root);
        const auto orphan=work+"/job-AAAAAA",active=work+"/job-BBBBBB",worker=work+"/job-CCCCCC",legacy=work+"/job-DDDDDD";
        for(const auto &path:{orphan,active,worker,legacy}){QVERIFY(QDir().mkpath(path));QVERIFY(write(path+"/response.json.float","temporary pixels"));}
        const auto stale=QByteArray("2147483647\nHDRShelf\n")+QSysInfo::machineHostName().toUtf8()+"\n";
        for(const auto &path:{orphan,active,worker})QVERIFY(write(path+"/request.json","{\"managedJob\":true}"));
        QVERIFY(write(orphan+".owner.lock",stale));QVERIFY(write(worker+".owner.lock",stale));
        QLockFile owner(active+".owner.lock"),reader(worker+".worker.lock");owner.setStaleLockTime(0);reader.setStaleLockTime(0);
        QVERIFY(owner.tryLock());QVERIFY(reader.tryLock());
        QString error;QVERIFY2(CacheStore::trim(root,0,&error),qPrintable(error));
        QVERIFY(!QFileInfo::exists(orphan));
        QVERIFY(!QFileInfo::exists(orphan+".owner.lock"));QVERIFY(!QFileInfo::exists(orphan+".worker.lock"));
        for(const auto &path:{active,worker,legacy})QVERIFY(QFileInfo::exists(path+"/response.json.float"));
        reader.unlock();
        QVERIFY(CacheStore::trim(root,0,&error));QVERIFY(!QFileInfo::exists(worker));
    }
    void abandonedJobCleanupDoesNotFollowRequestLinks() {
#ifdef Q_OS_UNIX
        QTemporaryDir tmp;const auto root=tmp.filePath("HDRShelf-cache-v1"),job=root+"/work/job-AAAAAA";
        QVERIFY(CacheStore::prepare(root));QVERIFY(QDir().mkpath(job));
        const auto source=tmp.filePath("source.hdr");QVERIFY(write(source,"{\"managedJob\":true}"));
        QVERIFY(::symlink(QFile::encodeName(source).constData(),QFile::encodeName(job+"/request.json").constData())==0);
        QVERIFY(CacheStore::trim(root,0));QVERIFY(QFileInfo::exists(job));QVERIFY(QFileInfo::exists(source));
#endif
    }
    void legacyCacheMovesWithoutOverwriting() {
        QTemporaryDir tmp;const auto root=tmp.filePath("HDRShelf-cache-v1");
        const auto legacy=tmp.filePath("thumbnails");QString error;
        QVERIFY(CacheStore::prepare(root));QVERIFY(QDir().mkpath(legacy));
        const auto name=QString(64,'b')+".png";
        QVERIFY(write(legacy+"/"+name));QVERIFY(write(legacy+"/unrelated.txt"));
        QVERIFY2(CacheStore::migrateLegacy(tmp.path(),root,&error),qPrintable(error));
        QVERIFY(!QFileInfo::exists(legacy));
        QVERIFY(QFileInfo::exists(CacheStore::thumbnails(root)+"/"+name));
        QVERIFY(QFileInfo::exists(CacheStore::thumbnails(root)+"/unrelated.txt"));
        QVERIFY(CacheStore::migrateLegacy(tmp.path(),root));
        QVERIFY(QDir().mkpath(legacy));QVERIFY(write(legacy+"/"+name,"different"));
        QVERIFY(CacheStore::migrateLegacy(tmp.path(),root));
        QFile moved(CacheStore::thumbnails(root)+"/"+name);QVERIFY(moved.open(QIODevice::ReadOnly));QCOMPARE(moved.readAll(),QByteArray("keep"));moved.close();
        QVERIFY(QFileInfo::exists(legacy+"/"+name));
        QVERIFY(CacheStore::clear(root));QVERIFY(QFileInfo::exists(CacheStore::thumbnails(root)+"/unrelated.txt"));
        const auto custom=tmp.filePath("custom/HDRShelf-cache-v1");QVERIFY(CacheStore::prepare(custom));
        QVERIFY(CacheStore::migrateLegacy(tmp.path(),custom));
        QVERIFY(QFileInfo::exists(legacy+"/"+name));QVERIFY(!QFileInfo::exists(CacheStore::thumbnails(custom)+"/"+name));
    }
    void clearOnlyOwnedFiles() {
        QTemporaryDir tmp;const auto root=tmp.filePath("HDRShelf-cache-v1");QString error;
        QVERIFY2(CacheStore::prepare(root,&error),qPrintable(error));
        const auto png=CacheStore::thumbnails(root)+"/"+QString(64,'a')+".png";
        QVERIFY(write(png));
        const auto job=CacheStore::work(root)+"/job-Abc123";
        QVERIFY(QDir().mkpath(job+"/nested"));QVERIFY(write(job+"/nested/full.raw"));
        const QStringList untouched={tmp.filePath("source.hdr"),root+"/catalog.sqlite",root+"/favorites.json",
            CacheStore::thumbnails(root)+"/unrelated.png",CacheStore::work(root)+"/my-file.exr"};
        for(const auto &path:untouched)QVERIFY(write(path));
        QVERIFY2(CacheStore::clear(root,&error),qPrintable(error));
        QVERIFY(!QFileInfo::exists(png));QVERIFY(!QFileInfo::exists(job));
        for(const auto &path:untouched){QFile f(path);QVERIFY(f.open(QIODevice::ReadOnly));QCOMPARE(f.readAll(),QByteArray("keep"));}
        QVERIFY(CacheStore::prepare(root,&error));QVERIFY(CacheStore::clear(root,&error));
    }
    void trimmingPreservesSourcesAndRecentThumbnails() {
        QTemporaryDir tmp;const auto root=tmp.filePath("HDRShelf-cache-v1");QString error;
        QVERIFY(CacheStore::prepare(root));
        const auto old=CacheStore::thumbnails(root)+"/"+QString(64,'a')+".png";
        const auto recent=CacheStore::thumbnails(root)+"/"+QString(64,'b')+".png";
        const auto source=CacheStore::thumbnails(root)+"/source.png";
        QVERIFY(write(old,"1234"));QVERIFY(write(recent,"5678"));QVERIFY(write(source,"source"));
        QFile oldFile(old);QVERIFY(oldFile.open(QIODevice::ReadWrite));
        QVERIFY(oldFile.setFileTime(QDateTime::currentDateTimeUtc().addDays(-1),QFileDevice::FileModificationTime));oldFile.close();
        QVERIFY2(CacheStore::trim(root,4,&error),qPrintable(error));
        QVERIFY(!QFileInfo::exists(old));QVERIFY(QFileInfo::exists(recent));QVERIFY(QFileInfo::exists(source));
        QVERIFY(!CacheStore::trim(root,-1));QVERIFY(QFileInfo::exists(recent));
        QVERIFY(CacheStore::trim(root,0));QVERIFY(!QFileInfo::exists(recent));QVERIFY(QFileInfo::exists(source));
        QVERIFY(QFile::remove(root+"/.hdrshelf-cache"));QVERIFY(write(recent));
        QVERIFY(!CacheStore::trim(root,0));QVERIFY(QFileInfo::exists(recent));
    }
    void removeSingleThumbnailSafely() {
        QTemporaryDir tmp;QVERIFY(tmp.isValid());QString error;
        const auto root=tmp.filePath("HDRShelf-cache-v1"),key=QString(64,'a');
        QVERIFY(!CacheStore::removeThumbnail(root,key,&error));QVERIFY(!error.isEmpty());
        QVERIFY(!QFileInfo::exists(root));
        QVERIFY(CacheStore::prepare(root));
        const auto thumbnail=CacheStore::thumbnails(root)+"/"+key+".png";
        const auto other=CacheStore::thumbnails(root)+"/"+QString(64,'b')+".png";
        const auto source=tmp.filePath("source.hdr");
        QVERIFY(write(thumbnail));QVERIFY(write(other,"other cache"));QVERIFY(write(source,"source contents"));
        for(const auto &invalid:QStringList{"", "../source", key+".png", key+"/nested", key+"\n", QString(64,'g')}) {
            QVERIFY(!CacheStore::removeThumbnail(root,invalid,&error));QVERIFY(!error.isEmpty());
            QVERIFY(QFileInfo::exists(thumbnail));
        }
        QVERIFY(CacheStore::removeThumbnail(root,key,&error));QVERIFY(error.isEmpty());QVERIFY(!QFileInfo::exists(thumbnail));
        QVERIFY(CacheStore::removeThumbnail(root,key,&error));QVERIFY(error.isEmpty());
        QVERIFY(QDir().mkpath(thumbnail));QVERIFY(write(thumbnail+"/keep"));
        QVERIFY(!CacheStore::removeThumbnail(root,key,&error));QVERIFY(!error.isEmpty());
        QVERIFY(QFileInfo::exists(thumbnail+"/keep"));
        QFile preserved(other);QVERIFY(preserved.open(QIODevice::ReadOnly));QCOMPARE(preserved.readAll(),QByteArray("other cache"));
        QFile original(source);QVERIFY(original.open(QIODevice::ReadOnly));QCOMPARE(original.readAll(),QByteArray("source contents"));
        QVERIFY(QFile::remove(root+"/.hdrshelf-cache"));
        QVERIFY(!CacheStore::removeThumbnail(root,QString(64,'b'),&error));QVERIFY(QFileInfo::exists(other));
    }
    void invalidAndUnmarkedRoots() {
        QTemporaryDir tmp;QString error;
        QVERIFY(!CacheStore::prepare(tmp.path(),&error));QVERIFY(!error.isEmpty());
        QVERIFY(!CacheStore::prepare("HDRShelf-cache-v1",&error));
        const auto root=tmp.filePath("HDRShelf-cache-v1");QVERIFY(QDir().mkpath(root));
        QVERIFY(write(root+"/important.exr"));
        QVERIFY(!CacheStore::prepare(root,&error));QVERIFY(!CacheStore::clear(root,&error));
        QVERIFY(QFileInfo::exists(root+"/important.exr"));
        QVERIFY(!QFileInfo::exists(root+"/.hdrshelf-cache"));
        QVERIFY(QFile::remove(root+"/important.exr"));QVERIFY(write(root+"/.hdrshelf-cache","wrong version"));
        QVERIFY(!CacheStore::prepare(root,&error));QVERIFY(!CacheStore::clear(root,&error));
    }
    void settingsSelectDedicatedChild() {
        QTemporaryDir tmp;
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,tmp.filePath("settings"));
        QCoreApplication::setOrganizationName("HDRShelfCacheTests");QCoreApplication::setApplicationName("Cache");
        QSettings settings;settings.clear();
        QCOMPARE(CacheStore::rootFor(tmp.path()),tmp.filePath("HDRShelf-cache-v1"));
        settings.setValue("cache/parent",tmp.filePath("chosen"));settings.sync();
        QCOMPARE(CacheStore::rootFor(tmp.path()),tmp.filePath("chosen/HDRShelf-cache-v1"));
        settings.clear();
    }
    void junctionsNeverTraversed_data() {
        QTest::addColumn<QString>("location");
        for(const auto &location:{"root","thumbnails","work","job","nested","legacy","thumbnail-file"})
            QTest::newRow(location)<<QString::fromLatin1(location);
    }
    void junctionsNeverTraversed() {
#ifndef Q_OS_WIN
        QSKIP("Windows junction fixture.");
#else
        QFETCH(QString,location);
        QTemporaryDir tmp;QVERIFY(tmp.isValid());
        const auto root=tmp.filePath("HDRShelf-cache-v1"),outside=tmp.filePath("outside");
        QVERIFY(QDir().mkpath(outside));
        const auto source=outside+"/source.hdr",hash=outside+"/"+QString(64,'a')+".png";
        QVERIFY(write(source,"source contents"));QVERIFY(write(hash,"outside thumbnail"));
        QString alias=root;
        if(location!="root")QVERIFY(CacheStore::prepare(root));
        if(location=="thumbnails"||location=="work") {
            alias=root+"/"+location;QVERIFY(QDir().rmdir(alias));
        } else if(location=="job")alias=CacheStore::work(root)+"/job-ABC123";
        else if(location=="nested") {
            const auto job=CacheStore::work(root)+"/job-ABC123";
            QVERIFY(QDir().mkpath(job+"/nested"));alias=job+"/nested/link";
        } else if(location=="legacy")alias=tmp.filePath("thumbnails");
        else if(location=="thumbnail-file")alias=CacheStore::thumbnails(root)+"/"+QString(64,'b')+".png";
        // Unlink the junction itself before QTemporaryDir cleans up the fixture,
        // including early assertion exits. Never recursively delete its target.
        struct UnlinkJunction { QString path; ~UnlinkJunction(){if(QFileInfo(path).isJunction())QDir().rmdir(path);} } cleanup{alias};
        QProcess mklink;
        mklink.start("cmd.exe",{"/c","mklink","/J",QDir::toNativeSeparators(alias),QDir::toNativeSeparators(outside)});
        if(!mklink.waitForFinished(10000)||mklink.exitCode()!=0)QSKIP("Cannot create a directory junction in this environment");
        QVERIFY(QFileInfo(alias).isJunction());QString error;
        if(location=="legacy") {
            QVERIFY(!CacheStore::migrateLegacy(tmp.path(),root,&error));QVERIFY(!error.isEmpty());
            QVERIFY(QFileInfo(alias).isJunction());
        } else {
            QVERIFY(!CacheStore::clear(root,&error));QVERIFY(!error.isEmpty());
            QVERIFY(QFileInfo(alias).isJunction());
            if(location=="root"||location=="thumbnails"||location=="work") {
                QVERIFY(!CacheStore::prepare(root,&error));QVERIFY(!error.isEmpty());
                QVERIFY(!CacheStore::removeThumbnail(root,QString(64,'a'),&error));QVERIFY(!error.isEmpty());
                QVERIFY(!CacheStore::trim(root,0,&error));QVERIFY(!error.isEmpty());
                QVERIFY(!CacheStore::migrateLegacy(tmp.path(),root,&error));QVERIFY(!error.isEmpty());
            } else {
                const auto disposable=CacheStore::thumbnails(root)+"/"+QString(64,'c')+".png";
                QVERIFY(write(disposable,"owned thumbnail"));
                QVERIFY(CacheStore::trim(root,0));
                QVERIFY(!QFileInfo::exists(disposable));QVERIFY(QFileInfo(alias).isJunction());
                if(location=="thumbnail-file") {
                    QVERIFY(!CacheStore::removeThumbnail(root,QString(64,'b'),&error));QVERIFY(!error.isEmpty());
                }
            }
        }
        QFile original(source);QVERIFY(original.open(QIODevice::ReadOnly));QCOMPARE(original.readAll(),QByteArray("source contents"));
        QFile originalThumbnail(hash);QVERIFY(originalThumbnail.open(QIODevice::ReadOnly));QCOMPARE(originalThumbnail.readAll(),QByteArray("outside thumbnail"));
        QVERIFY(!QFileInfo::exists(outside+"/.hdrshelf-cache"));
        QVERIFY(!QFileInfo::exists(outside+"/thumbnails"));QVERIFY(!QFileInfo::exists(outside+"/work"));
#endif
    }
    void symlinksNeverTraversed() {
#ifndef Q_OS_UNIX
        QSKIP("Unix link fixture; Windows directory-link creation may require privileges.");
#else
        QTemporaryDir tmp;const auto root=tmp.filePath("HDRShelf-cache-v1");const auto outside=tmp.filePath("outside");
        QVERIFY(QDir().mkpath(outside));QVERIFY(write(outside+"/source.hdr"));
        QVERIFY(::symlink(QFile::encodeName(outside).constData(),QFile::encodeName(root).constData())==0);
        QVERIFY(!CacheStore::prepare(root));QVERIFY(!CacheStore::clear(root));QVERIFY(QFile::remove(root));
        QVERIFY(CacheStore::prepare(root));QVERIFY(QDir().rmdir(CacheStore::thumbnails(root)));
        QVERIFY(::symlink(QFile::encodeName(outside).constData(),QFile::encodeName(CacheStore::thumbnails(root)).constData())==0);
        QVERIFY(!CacheStore::prepare(root));QVERIFY(!CacheStore::clear(root));QVERIFY(QFile::remove(CacheStore::thumbnails(root)));
        QVERIFY(CacheStore::prepare(root));QVERIFY(QDir().rmdir(CacheStore::work(root)));
        QVERIFY(::symlink(QFile::encodeName(outside).constData(),QFile::encodeName(CacheStore::work(root)).constData())==0);
        QVERIFY(!CacheStore::prepare(root));QVERIFY(!CacheStore::clear(root));QVERIFY(!CacheStore::trim(root,0));QVERIFY(QFile::remove(CacheStore::work(root)));
        QVERIFY(CacheStore::prepare(root));const auto job=CacheStore::work(root)+"/job-ABC123";
        QVERIFY(::symlink(QFile::encodeName(outside).constData(),QFile::encodeName(job).constData())==0);
        QVERIFY(CacheStore::clear(root));QVERIFY(!QFileInfo::exists(job));QVERIFY(QFileInfo::exists(outside+"/source.hdr"));
        QVERIFY(QDir().mkpath(job));
        QVERIFY(::symlink(QFile::encodeName(outside).constData(),QFile::encodeName(job+"/link").constData())==0);
        QVERIFY(CacheStore::clear(root));QVERIFY(!QFileInfo::exists(job));QVERIFY(QFileInfo::exists(outside+"/source.hdr"));
        const auto key=QString(64,'a'),thumbnail=CacheStore::thumbnails(root)+"/"+key+".png";
        QVERIFY(::symlink(QFile::encodeName(outside+"/source.hdr").constData(),QFile::encodeName(thumbnail).constData())==0);
        QVERIFY(CacheStore::removeThumbnail(root,key));QVERIFY(!QFileInfo(thumbnail).isSymLink());
        QVERIFY(QFileInfo::exists(outside+"/source.hdr"));
        QVERIFY(::symlink(QFile::encodeName(outside+"/missing.hdr").constData(),QFile::encodeName(thumbnail).constData())==0);
        QVERIFY(CacheStore::removeThumbnail(root,key));QVERIFY(!QFileInfo(thumbnail).isSymLink());
        const auto oldPath=tmp.filePath("thumbnails");
        QVERIFY(::symlink(QFile::encodeName(outside).constData(),QFile::encodeName(oldPath).constData())==0);
        QVERIFY(!CacheStore::migrateLegacy(tmp.path(),root));QVERIFY(QFileInfo::exists(outside+"/source.hdr"));
#endif
    }
};
QTEST_GUILESS_MAIN(CacheStoreTests)
#include "test_cache_store.moc"
