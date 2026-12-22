#include "folder_watcher.h"
#include "library.h"
#include <QElapsedTimer>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

#ifdef Q_OS_WIN
#include "eject_notice_win.h"
#include <dbt.h>
#endif

using namespace hdr;

namespace {

void touch(const QString &path, const QByteArray &content = "x")
{
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(content);
}

} // namespace

class WatcherTest : public QObject {
    Q_OBJECT
private slots:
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

    void watcherFollowsFoldersTakenOverByAParent()
    {
        // "sub" was a library folder (7) until its parent was added (8), which
        // absorbed it. Changes inside must now be reported for the parent.
        QTemporaryDir files;
        QDir(files.path()).mkpath("sub");
        const QString parent = normalizedPath(files.path());
        FolderWatcher watcher;
        watcher.setDelay(200);
        watcher.watch(7, {parent + "/sub"});
        watcher.watch(8, {parent, parent + "/sub"});
        QSignalSpy spy(&watcher, &FolderWatcher::changed);
        touch(files.filePath("sub/new.hdr"));
        QVERIFY(spy.wait(10000));
        QCOMPARE(spy.size(), 1);
        QCOMPARE(spy.first().first().toLongLong(), 8);
    }

    void watchedFoldersCanBeRenamed()
    {
        // People tidy up their folders while the app is running. Windows does
        // not allow that for a folder with an open handle somewhere inside.
        QTemporaryDir files;
        QVERIFY(QDir(files.path()).mkpath("old name/inner"));
        const QString root = normalizedPath(files.path());
        FolderWatcher watcher;
        watcher.setDelay(200);
        watcher.watch(7, {root, root + "/old name", root + "/old name/inner"});
        QSignalSpy spy(&watcher, &FolderWatcher::changed);
        QVERIFY(QDir(root).rename("old name", "new name"));
        QVERIFY(spy.wait(10000));

        // The scan that follows tells where to look from now on.
        watcher.watch(7, {root, root + "/new name", root + "/new name/inner"});
        spy.clear();
        touch(root + "/new name/inner/new.hdr");
        QVERIFY(spy.wait(10000));
        QCOMPARE(spy.first().first().toLongLong(), 7);
    }

    void changesDuringAScanAreNotForgotten()
    {
        QTemporaryDir files;
        const QString root = normalizedPath(files.path());
        FolderWatcher watcher;
        watcher.setDelay(500);
        watcher.watch(7, {root});
        QSignalSpy spy(&watcher, &FolderWatcher::changed);
        touch(files.filePath("late.hdr"));
        QTest::qWait(200); // The change has been noticed, but not reported yet.
        watcher.watch(7, {root}); // A scan that started before it ends now.
        QVERIFY(spy.wait(10000));
    }

    void overwrittenFilesAreNoticed()
    {
#ifndef Q_OS_WIN
        QSKIP("Only the Windows watcher reports this; elsewhere the next scan finds it.");
#endif
        QTemporaryDir files;
        touch(files.filePath("sky.hdr"), "before");
        FolderWatcher watcher;
        watcher.setDelay(200);
        watcher.watch(7, {normalizedPath(files.path())});
        QSignalSpy spy(&watcher, &FolderWatcher::changed);
        touch(files.filePath("notes.txt"), "of no interest");
        QVERIFY(!spy.wait(1500));
        touch(files.filePath("sky.hdr"), "after, and longer");
        QVERIFY(spy.wait(10000));
    }

    void aBusyFolderIsReportedAllTheSame()
    {
        // A program that never stops writing must not put off the news for ever.
        QTemporaryDir files;
        FolderWatcher watcher;
        watcher.setDelay(100);
        watcher.watch(7, {normalizedPath(files.path())});
        QSignalSpy spy(&watcher, &FolderWatcher::changed);
        QElapsedTimer writing;
        writing.start();
        for (int i = 0; spy.isEmpty() && writing.elapsed() < 10000; ++i) {
            touch(files.filePath(QString("frame%1.hdr").arg(i)));
            QTest::qWait(20);
        }
        QCOMPARE(spy.size(), 1);
        QVERIFY(writing.elapsed() >= 1500); // but it did wait for the end
    }

    void excludedFoldersStayQuiet()
    {
        QTemporaryDir files;
        const QString root = normalizedPath(files.path());
        QVERIFY(QDir(root).mkpath("renders/today"));
        QVERIFY(QDir(root).mkpath("skies"));
        FolderWatcher watcher;
        watcher.setDelay(100);
        watcher.watch(7, {root, root + "/skies"}, {root + "/Renders"});
        QSignalSpy spy(&watcher, &FolderWatcher::changed);
        touch(root + "/renders/frame.hdr");
        touch(root + "/renders/today/frame.exr");
        QVERIFY(QDir(root).mkpath("renders/tomorrow"));
        QVERIFY(!spy.wait(1500));
        touch(root + "/skies/dawn.hdr");
        QVERIFY(spy.wait(10000));
        // No longer excluded.
        watcher.watch(7, {root, root + "/skies", root + "/renders"}, {});
        QTest::qWait(300);
        spy.clear();
        touch(root + "/renders/frame2.hdr");
        QVERIFY(spy.wait(10000));
    }

    void theDriveCanBeEjected()
    {
#ifndef Q_OS_WIN
        QSKIP("Only Windows asks before a drive is ejected.");
#else
        // There is no drive to eject here, so the question is asked by hand.
        QTemporaryDir files;
        TreeWatch watch(normalizedPath(files.path()));
        QVERIFY(watch.alive());
        QSignalSpy spy(&watch, &TreeWatch::changed);
        const HWND window = FindWindowExW(HWND_MESSAGE, nullptr, EjectNotice::WindowClass, nullptr);
        QVERIFY(window);
        DEV_BROADCAST_HANDLE subject = {};
        subject.dbch_size = sizeof(subject);
        subject.dbch_devicetype = DBT_DEVTYP_HANDLE;
        const auto tell = [&](WPARAM event) {
            return SendMessageW(window, WM_DEVICECHANGE, event, reinterpret_cast<LPARAM>(&subject));
        };
        QCOMPARE(tell(DBT_DEVICEQUERYREMOVE), LRESULT(TRUE));
        QVERIFY(!watch.alive()); // Everything on the drive has been let go of.
        tell(DBT_DEVICEQUERYREMOVEFAILED);
        QTRY_VERIFY(watch.alive());
        QCOMPARE(spy.size(), 1);
        touch(files.filePath("new.hdr"));
        QVERIFY(spy.wait(10000));
#endif
    }
};

QTEST_GUILESS_MAIN(WatcherTest)
#include "test_watcher.moc"
