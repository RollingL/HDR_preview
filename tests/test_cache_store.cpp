#include "cache_store.h"
#include <QtTest>
#include <QTemporaryDir>
#include <QSettings>
#include <QFile>
#include <QDir>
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
        QVERIFY(CacheStore::prepare(root));const auto job=CacheStore::work(root)+"/job-ABC123";
        QVERIFY(QDir().mkpath(job));
        QVERIFY(::symlink(QFile::encodeName(outside).constData(),QFile::encodeName(job+"/link").constData())==0);
        QVERIFY(CacheStore::clear(root));QVERIFY(!QFileInfo::exists(job));QVERIFY(QFileInfo::exists(outside+"/source.hdr"));
        const auto oldPath=tmp.filePath("thumbnails");
        QVERIFY(::symlink(QFile::encodeName(outside).constData(),QFile::encodeName(oldPath).constData())==0);
        QVERIFY(!CacheStore::migrateLegacy(tmp.path(),root));QVERIFY(QFileInfo::exists(outside+"/source.hdr"));
#endif
    }
};
QTEST_GUILESS_MAIN(CacheStoreTests)
#include "test_cache_store.moc"
