#include "file_operations.h"
#include "gallery.h"
#include "scan.h"
#include "cache_store.h"
#include <QtTest>
#include <QTemporaryDir>
#include <QFile>
#include <QDir>
#include <QMimeData>
#include <QAction>
#include <QListView>
#include <QMessageBox>
#include <QTimer>
#include <QAbstractButton>
#include <QPushButton>
#include <QDialogButtonBox>
#include <QTextEdit>
#include <QProcess>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QtConcurrent>
#ifndef Q_OS_WIN
#include <unistd.h>
#endif
using namespace hdr;
#if defined(Q_OS_WIN) || defined(Q_OS_MACOS)
namespace {
bool runAclTool(const QString &program,const QStringList &arguments,QByteArray *output=nullptr) {
    QProcess process;process.start(program,arguments);
    if(!process.waitForStarted(5000))return false;
    if(!process.waitForFinished(10000)){process.kill();process.waitForFinished(5000);return false;}
    if(output)*output=process.readAllStandardOutput();
    return process.exitStatus()==QProcess::NormalExit&&process.exitCode()==0;
}
}
#endif
class FileOperationTests:public QObject {
    Q_OBJECT
    static Entry makeFile(const QString &path) {QFile file(path);if(!file.open(QIODevice::WriteOnly))return {};file.write("temporary fixture");file.close();Entry e;e.path=normalizedPath(path);e.displayPath=displayPathForFile(path);e.version=fileVersion(e.path);return e;}
private slots:
    void competingSharedCopiesKeepBothSourcesAndOneCompleteDestination() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        for (const auto &folder : {"a", "b", "shared"}) QVERIFY(QDir(dir.path()).mkpath(folder));
        const auto first = makeFile(dir.filePath("a/Mixed Case 素材.HDR"));
        const auto second = makeFile(dir.filePath("b/Mixed Case 素材.HDR"));
        const QByteArray secondBytes(5 * 1024 * 1024, 'B');
        QFile input(second.path);
        QVERIFY(input.open(QIODevice::WriteOnly | QIODevice::Truncate));
        QCOMPARE(input.write(secondBytes), secondBytes.size());
        input.close();
        Entry updated = second;
        updated.version = fileVersion(second.path);
        const auto shared = dir.filePath("shared");
        auto a = QtConcurrent::run(copyToSharedAssets, Entries{first}, shared, Cancel{});
        auto b = QtConcurrent::run(copyToSharedAssets, Entries{updated}, shared, Cancel{});
        const auto firstResult = a.result().front(), secondResult = b.result().front();
        QCOMPARE(int(firstResult.success) + int(secondResult.success), 1);
        QCOMPARE((firstResult.success ? secondResult : firstResult).code, QString("exists"));

        QFile destination(dir.filePath("shared/Mixed Case 素材.HDR"));
        QVERIFY(destination.open(QIODevice::ReadOnly));
        QCOMPARE(destination.readAll(), firstResult.success ? QByteArray("temporary fixture") : secondBytes);
        QCOMPARE(fileVersion(first.path), first.version);
        QCOMPARE(fileVersion(updated.path), updated.version);
        QCOMPARE(QDir(shared).entryList(QDir::Files | QDir::Hidden), QStringList{"Mixed Case 素材.HDR"});
    }
    void invalidSharedCopiesNeverPublishFiles() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto shared = dir.filePath("shared");
        QVERIFY(QDir().mkpath(shared));
        const auto source = makeFile(dir.filePath("Source.exr"));
        QCOMPARE(copyToSharedAssets({source}, dir.filePath("offline")).front().code, QString("destination"));
        const auto canceled = std::make_shared<std::atomic_bool>(true);
        const auto result = copyToSharedAssets({source}, shared, canceled).front();
        QCOMPARE(result.code, QString("canceled"));
        QVERIFY(result.remainingTemporaryPath.isEmpty());
        QFile revised(source.path);
        QVERIFY(revised.open(QIODevice::Append));
        QVERIFY(revised.write("changed") > 0);
        revised.close();
        QCOMPARE(copyToSharedAssets({source}, shared).front().code, QString("changed"));
        QVERIFY(QDir(shared).entryList(QDir::Files | QDir::Hidden).isEmpty());
        QVERIFY(QFileInfo::exists(source.path));
    }
    void sharedCopyReportsLeftoverWhenCleanupIsDenied() {
#if defined(Q_OS_WIN) || defined(Q_OS_MACOS)
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto shared = dir.filePath("shared");
        QVERIFY(QDir().mkpath(shared));
        const auto source = makeFile(dir.filePath("Source.exr"));
        QVERIFY(!source.version.isEmpty());
        const auto existing = makeFile(dir.filePath("shared/Existing.hdr"));
        QVERIFY(!existing.version.isEmpty());
#ifdef Q_OS_WIN
        QByteArray identity;
        if (!runAclTool("whoami", {"/user", "/fo", "csv", "/nh"}, &identity))
            QSKIP("whoami is unavailable for the temporary Windows ACL fixture");
        const auto sid = QRegularExpression("S-[0-9]+(?:-[0-9]+)+").match(QString::fromLocal8Bit(identity)).captured();
        if (sid.isEmpty()) QSKIP("Unable to determine current Windows user SID");
        const auto target = QDir::toNativeSeparators(shared);
        const auto restore = [&] { return runAclTool("icacls", {target, "/remove:d", "*" + sid, "/T", "/C", "/Q"}); };
#else
        const auto restore = [&] { return runAclTool("/bin/chmod", {"-RN", shared}); };
#endif
        auto restoreOnExit = qScopeGuard([&] { if (!restore()) qWarning("Failed to restore the temporary copy ACL"); });
#ifdef Q_OS_WIN
        if (!runAclTool("icacls", {target, "/deny", "*" + sid + ":(OI)(CI)(DE,DC)", "/Q"}))
            QSKIP("Filesystem does not support the temporary Windows ACL fixture");
#else
        if (!runAclTool("/bin/chmod", {"+a", "everyone deny delete_child", shared}) ||
            !runAclTool("/bin/chmod", {"+a", "everyone deny delete,file_inherit,only_inherit", shared}))
            QSKIP("Filesystem does not support the temporary macOS ACL fixture");
#endif
        const auto probe = makeFile(dir.filePath("shared/acl-probe.txt"));
        QVERIFY(!probe.version.isEmpty());
        if (QFile::remove(probe.path)) QSKIP("Temporary ACL did not deny removal");

        const auto result = copyToSharedAssets({source}, shared).front();
        QVERIFY(!result.success);
        QCOMPARE(result.code, QString("publish"));
        QVERIFY(!result.error.isEmpty());
        const auto partials = QDir(shared).entryList({".hdrshelf-copy-*.part"}, QDir::Files | QDir::Hidden);
        QCOMPARE(partials.size(), 1);
        QCOMPARE(result.remainingTemporaryPath, QDir(shared).filePath(partials.front()));
        QFile partial(result.remainingTemporaryPath);
        QVERIFY(partial.open(QIODevice::ReadOnly));
        QCOMPARE(partial.readAll(), QByteArray("temporary fixture"));
        partial.close();
        QVERIFY(!QFileInfo::exists(dir.filePath("shared/Source.exr")));
        QCOMPARE(fileVersion(source.path), source.version);
        QFile original(existing.path);
        QVERIFY(original.open(QIODevice::ReadOnly));
        QCOMPARE(original.readAll(), QByteArray("temporary fixture"));
        original.close();
        QVERIFY(restore());
        restoreOnExit.dismiss();
#else
        QSKIP("This platform does not have a temporary delete-denial ACL fixture");
#endif
    }
    void changedMissingAndEmptyVersionsNeverReachTrash() {
        QTemporaryDir dir;auto changed=makeFile(dir.filePath("Changed.HDR"));auto missing=changed;missing.path=dir.filePath("Missing.EXR");auto empty=makeFile(dir.filePath("Empty.HDR"));empty.version.clear();
        QFile file(changed.path);QVERIFY(file.open(QIODevice::Append));file.write("changed");file.close();int calls=0;
        auto results=trashFiles({changed,missing,empty},{},[&](const QString &,QString *){++calls;return true;});QCOMPARE(calls,0);QCOMPARE(results.size(),3);QVERIFY(!results[0].success);QCOMPARE(results[0].code,QString("changed"));QVERIFY(results[1].success);QCOMPARE(results[1].code,QString("unavailable"));QVERIFY(!results[2].success);QVERIFY(QFile::exists(changed.path));
    }
    void confirmedMissingDeletionClearsIndexAndThumbnail_data() {
        QTest::addColumn<bool>("unsafeCache");
        QTest::addColumn<QString>("unavailableKind");
        QTest::newRow("clears-missing")<<false<<QString("missing");
        QTest::newRow("clears-offline-parent")<<false<<QString("offline");
        QTest::newRow("clears-unreadable-file")<<false<<QString("unreadable-file");
        QTest::newRow("clears-unreadable-parent")<<false<<QString("unreadable-parent");
        QTest::newRow("cache-failure-keeps-record")<<true<<QString("missing");
    }
    void confirmedMissingDeletionClearsIndexAndThumbnail() {
        QFETCH(bool,unsafeCache);QFETCH(QString,unavailableKind);
        if(unavailableKind.startsWith("unreadable")) {
#ifndef Q_OS_WIN
            if(geteuid()==0)QSKIP("Root bypasses Unix permissions");
#endif
        }
        QTemporaryDir dir;const auto sourceDir=dir.filePath("source");QVERIFY(QDir().mkpath(sourceDir));
        auto gone=makeFile(sourceDir+"/Gone.HDR"),keep=makeFile(dir.filePath("Keep.HDR"));
        Catalog catalog(dir.filePath("data"));QVERIFY(catalog.open());catalog.upsert({gone,keep});
        const auto root=dir.filePath("HDRShelf-cache-v1");QVERIFY(CacheStore::prepare(root));
        DecodeService decoder(CacheStore::thumbnails(root));
        QImage image(16,16,QImage::Format_RGB32);image.fill(Qt::red);QVERIFY(image.save(decoder.thumbnailPath(gone)));QVERIFY(image.save(decoder.thumbnailPath(keep)));
        struct RestorePermissions {
            QString path;QFileDevice::Permissions permissions{};
#ifdef Q_OS_WIN
            QString sid;
#endif
            bool restore() {
                if(path.isEmpty())return true;
#ifdef Q_OS_WIN
                const bool ok=runAclTool("icacls",{QDir::toNativeSeparators(path),"/remove:d","*"+sid,"/T","/C","/Q"});
#else
                const bool ok=QFile::setPermissions(path,permissions);
#endif
                if(ok)path.clear();
                return ok;
            }
            ~RestorePermissions(){if(!restore())qWarning("Failed to restore permissions on temporary test fixture");}
        } restore;
        if(unavailableKind=="missing")QVERIFY(QFile::remove(gone.path));
        else if(unavailableKind=="offline")QVERIFY(QDir().rename(sourceDir,dir.filePath("offline")));
        else {
            restore.path=unavailableKind=="unreadable-file"?gone.path:sourceDir;
#ifdef Q_OS_WIN
            QByteArray identity;
            if(!runAclTool("whoami",{"/user","/fo","csv","/nh"},&identity)) {
                restore.path.clear();QSKIP("whoami is unavailable for the temporary Windows ACL fixture");
            }
            restore.sid=QRegularExpression("S-[0-9]+(?:-[0-9]+)+").match(QString::fromLocal8Bit(identity)).captured();
            if(restore.sid.isEmpty()){restore.path.clear();QSKIP("Unable to determine current Windows user SID");}
            // Only deny data reads. Keep ACL modification rights so teardown is
            // always possible, and inherit the denial for a temporary directory.
            const auto permission=unavailableKind=="unreadable-parent"?QString("(OI)(CI)(RD)"):QString("(RD)");
            if(!runAclTool("icacls",{QDir::toNativeSeparators(restore.path),"/deny","*"+restore.sid+":"+permission,"/Q"})) {
                QVERIFY2(restore.restore(),"Unable to remove ACL denial from temporary fixture");
                QSKIP("Filesystem does not support the temporary Windows ACL denial fixture");
            }
#else
            restore.permissions=QFileInfo(restore.path).permissions();
            QVERIFY(QFile::setPermissions(restore.path,QFileDevice::Permissions{}));
#endif
            QFile probe(gone.path);
            if(probe.open(QIODevice::ReadOnly)) {
                probe.close();QVERIFY(restore.restore());
                QSKIP("Current process bypasses the temporary fixture's read denial");
            }
        }
        GalleryWindow window(catalog,decoder);window.setReadingPaused(true);
        auto *view=window.findChild<QListView*>("galleryView");
        for(int row=0;row<view->model()->rowCount();++row)if(view->model()->index(row,0).data().toString().contains("Gone"))view->selectionModel()->select(view->model()->index(row,0),QItemSelectionModel::ClearAndSelect);
        QCOMPARE(view->selectionModel()->selectedIndexes().size(),1);
        view->selectionModel()->selectedIndexes().front().data(Qt::DecorationRole);
        if(unsafeCache)QVERIFY(QFile::remove(root+"/.hdrshelf-cache"));
        QTimer dismiss;connect(&dismiss,&QTimer::timeout,&window,[&]{
            if(auto *confirm=window.findChild<QDialog*>("trashConfirmation"))confirm->accept();
            for(auto *box:window.findChildren<QMessageBox*>())box->accept();
        });dismiss.start(10);
        window.findChild<QAction*>("trashFilesAction")->trigger();
        QTRY_VERIFY_WITH_TIMEOUT(!window.fileOperationsBusy(),5000);
        if(unsafeCache) {
            QCOMPARE(catalog.entries().size(),2);QVERIFY(QFile::exists(decoder.thumbnailPath(gone)));
            QVERIFY(QFile::exists(keep.path));return;
        }
        QTRY_COMPARE_WITH_TIMEOUT(catalog.entries().size(),1,5000);
        QTRY_COMPARE(view->model()->rowCount(),1);
        QVERIFY(!QFile::exists(decoder.thumbnailPath(gone)));QVERIFY(QFile::exists(decoder.thumbnailPath(keep)));
        QVERIFY(QFile::exists(keep.path));QVERIFY(window.readingPaused());QVERIFY(!window.fileOperationsBusy());
        if(!restore.path.isEmpty()) {
            QVERIFY(restore.restore());
            QVERIFY(QFile::exists(gone.path));
        }
        if(unavailableKind=="offline")QVERIFY(QFile::exists(dir.filePath("offline/Gone.HDR")));
        // Reintroduce the same snapshot without its disk cache: stale pixels must not reappear.
        catalog.upsert({gone});QTRY_COMPARE(view->model()->rowCount(),2);
        for(int row=0;row<view->model()->rowCount();++row)if(view->model()->index(row,0).data().toString().contains("Gone"))QVERIFY(view->model()->index(row,0).data(Qt::DecorationRole).value<QPixmap>().isNull());
    }
    void unavailableParentAllowsCleanupButCancellationKeepsRecords() {
        QTemporaryDir dir;Entry entry;entry.path=dir.filePath("offline/Gone.HDR");entry.version="old";
        int calls=0;auto callback=[&](const QString &,QString *){++calls;return true;};
        auto offline=trashFiles({entry,entry},{},callback);QCOMPARE(offline.size(),1);QVERIFY(offline.front().success);QCOMPARE(offline.front().code,QString("unavailable"));
        entry.path=dir.filePath("Gone.HDR");auto cancel=std::make_shared<std::atomic_bool>(true);
        QCOMPARE(trashFiles({entry},cancel,callback).front().code,QString("canceled"));QCOMPARE(calls,0);
        entry.version.clear();QVERIFY(trashFiles({entry},{},callback).front().success);QCOMPARE(calls,0);
    }
    void danglingLinkIsNotConfirmedMissing() {
#ifndef Q_OS_WIN
        QTemporaryDir dir;const auto target=dir.filePath("Absent.HDR"),link=dir.filePath("Link.HDR");
        QVERIFY(QFile::link(target,link));Entry entry;entry.path=link;entry.version="old";
        int calls=0;auto result=trashFiles({entry},{},[&](const QString &,QString *){++calls;return true;});
        QVERIFY(!result.front().success);QCOMPARE(calls,0);QVERIFY(QFileInfo(link).isSymLink());
#else
        QSKIP("Unix symbolic-link fixture; Windows link creation requires privileges");
#endif
    }
    void perItemFailuresKeepSourcesAndDoNotRetry() {
        QTemporaryDir dir;auto first=makeFile(dir.filePath("One.HDR")),second=makeFile(dir.filePath("Two.EXR"));int calls=0;
        auto results=trashFiles({first,second,first},{},[&](const QString &path,QString *error){++calls;*error="回收站不可用";return path==first.path;});
        QCOMPARE(calls,2);QCOMPARE(results.size(),2);QVERIFY(results[0].success);QVERIFY(!results[1].success);QCOMPARE(results[1].error,QString("回收站不可用"));QVERIFY(QFile::exists(first.path));QVERIFY(QFile::exists(second.path));
    }
    void cancellationPreservesRemainingFiles() {
        QTemporaryDir dir;auto first=makeFile(dir.filePath("One.HDR")),second=makeFile(dir.filePath("Two.EXR"));auto cancel=std::make_shared<std::atomic_bool>(false);int calls=0;
        auto results=trashFiles({first,second},cancel,[&](const QString &,QString *){++calls;cancel->store(true);return true;});QCOMPARE(calls,1);QCOMPARE(results[1].code,QString("canceled"));QVERIFY(QFile::exists(second.path));
    }
    void deletingRequiresExplicitConfirmationAndRestoresPause() {
        QTemporaryDir dir;auto entry=makeFile(dir.filePath("Keep.HDR"));Catalog catalog(dir.filePath("data"));QVERIFY(catalog.open());catalog.upsert({entry});DecodeService decoder(dir.filePath("cache"));GalleryWindow window(catalog,decoder);window.setReadingPaused(true);
        auto *view=window.findChild<QListView*>("galleryView");QVERIFY(view);view->selectionModel()->select(view->model()->index(0,0),QItemSelectionModel::ClearAndSelect);
        auto *action=window.findChild<QAction*>("trashFilesAction");QVERIFY(action);
        bool confirmed=false;QTimer::singleShot(0,&window,[&]{auto *box=window.findChild<QDialog*>("trashConfirmation");if(!box)return;auto *buttons=box->findChild<QDialogButtonBox*>();auto *paths=box->findChild<QTextEdit*>("trashConfirmationPaths");confirmed=buttons&&buttons->button(QDialogButtonBox::No)->isDefault()&&paths&&paths->toPlainText().contains(QDir::toNativeSeparators(entry.displayPath));box->reject();});
        action->trigger();QVERIFY(confirmed);QVERIFY(window.readingPaused());QVERIFY(!window.fileOperationsBusy());QVERIFY(QFile::exists(entry.path));QCOMPARE(catalog.entries().front().version,entry.version);
        window.setReadingPaused(false);window.setFileOperationsBusy(true);QVERIFY(window.readingPaused());QVERIFY(!view->dragEnabled());window.setFileOperationsBusy(false);QVERIFY(!window.readingPaused());QVERIFY(view->dragEnabled());
    }
    void missingFilesStayIndexedWithoutRemovalAction() {
        QTemporaryDir dir;auto gone=makeFile(dir.filePath("Gone.HDR")),present=makeFile(dir.filePath("Present.HDR"));Catalog catalog(dir.filePath("data"));QVERIFY(catalog.open());catalog.upsert({gone,present});catalog.setFavorites({gone},true);catalog.setStatuses({gone.path,present.path},"missing","fixture");QVERIFY(QFile::remove(gone.path));DecodeService decoder(dir.filePath("cache"));GalleryWindow window(catalog,decoder);window.setReadingPaused(true);
        QVERIFY(!window.findChild<QAction*>("removeMissingAction"));
        QCOMPARE(window.findChild<QAction*>("trashFilesAction")->text(),QString("删除文件"));
        QCOMPARE(catalog.entries().size(),2);QVERIFY(QFile::exists(present.path));
        catalog.upsert({gone});bool favorite=false;for(const auto &e:catalog.entries())if(e.path==gone.path)favorite=e.favorite;QVERIFY(favorite);
    }
    void canceledScanCannotOverwriteCompletedFileOperation() {
        QTemporaryDir dir;auto entry=makeFile(dir.filePath("Keep.HDR"));Catalog catalog(dir.filePath("data"));QVERIFY(catalog.open());catalog.upsert({entry});DecodeService decoder(dir.filePath("cache"));GalleryWindow window(catalog,decoder);window.setReadingPaused(true);
        auto *scanner=window.findChild<ScanService*>();QVERIFY(scanner);
        window.setFileOperationsBusy(true);catalog.setStatus(entry.path,"missing","用户已移入回收站");window.setFileOperationsBusy(false);
        // A canceled scanner may have buffered this pre-operation snapshot.
        emit scanner->batch({entry});emit scanner->unavailableBatch({entry.path},"offline","旧扫描状态");
        QCOMPARE(catalog.entries().front().status,QString("missing"));
        emit scanner->finished(true);emit scanner->batch({entry});QCOMPARE(catalog.entries().front().status,QString("pending"));
    }
    void clipboardAndDragPreserveCaseAndOfferOnlyCopy() {
        QTemporaryDir dir;auto entry=makeFile(dir.filePath("Mixed Case.HDR"));DecodeService decoder(dir.filePath("cache"));GalleryModel model(decoder);model.setEntries({entry});
        QCOMPARE(filePathsText({entry}),QDir::toNativeSeparators(entry.displayPath));QCOMPARE(model.supportedDragActions(),Qt::DropActions(Qt::CopyAction));GalleryFilter proxy;proxy.setSourceModel(&model);QCOMPARE(proxy.supportedDragActions(),Qt::DropActions(Qt::CopyAction));QVERIFY(model.flags(model.index(0,0))&Qt::ItemIsDragEnabled);
        std::unique_ptr<QMimeData> mime(model.mimeData({model.index(0,0),model.index(0,0)}));QCOMPARE(mime->urls().size(),1);QCOMPARE(mime->urls().front().toLocalFile(),entry.displayPath);QVERIFY(QFile::exists(entry.path));
    }
};
QTEST_MAIN(FileOperationTests)
#include "test_file_operations.moc"
