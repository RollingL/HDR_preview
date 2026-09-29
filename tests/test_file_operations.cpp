#include "file_operations.h"
#include "gallery.h"
#include "scan.h"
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
using namespace hdr;
class FileOperationTests:public QObject {
    Q_OBJECT
    static Entry makeFile(const QString &path) {QFile file(path);if(!file.open(QIODevice::WriteOnly))return {};file.write("temporary fixture");file.close();Entry e;e.path=normalizedPath(path);e.displayPath=displayPathForFile(path);e.version=fileVersion(e.path);return e;}
private slots:
    void changedMissingAndEmptyVersionsNeverReachTrash() {
        QTemporaryDir dir;auto changed=makeFile(dir.filePath("Changed.HDR"));auto missing=changed;missing.path=dir.filePath("Missing.EXR");auto empty=changed;empty.path=dir.filePath("Empty.HDR");empty.version.clear();
        QFile file(changed.path);QVERIFY(file.open(QIODevice::Append));file.write("changed");file.close();int calls=0;
        auto results=trashFiles({changed,missing,empty},{},[&](const QString &,QString *){++calls;return true;});QCOMPARE(calls,0);QCOMPARE(results.size(),3);for(const auto &r:results){QVERIFY(!r.success);QCOMPARE(r.code,QString("changed"));}QVERIFY(QFile::exists(changed.path));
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
    void missingRemovalOnlyChangesIndexAndProtectsRecoveredFiles() {
        QTemporaryDir dir;auto gone=makeFile(dir.filePath("Gone.HDR")),present=makeFile(dir.filePath("Present.HDR"));Catalog catalog(dir.filePath("data"));QVERIFY(catalog.open());catalog.upsert({gone,present});catalog.setFavorites({gone},true);catalog.setStatuses({gone.path,present.path},"missing","fixture");QVERIFY(QFile::remove(gone.path));DecodeService decoder(dir.filePath("cache"));GalleryWindow window(catalog,decoder);window.setReadingPaused(true);
        auto *view=window.findChild<QListView*>("galleryView");auto *action=window.findChild<QAction*>("removeMissingAction");QVERIFY(action);view->selectAll();
        bool defaultCancel=false;QTimer::singleShot(0,&window,[&]{auto *dialog=window.findChild<QDialog*>("removeMissingConfirmation");if(!dialog)return;defaultCancel=dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::No)->isDefault();dialog->reject();});action->trigger();QVERIFY(defaultCancel);QCOMPARE(catalog.entries().size(),2);
        QTimer::singleShot(0,&window,[&]{if(auto *dialog=window.findChild<QDialog*>("removeMissingConfirmation"))dialog->accept();});action->trigger();QTRY_VERIFY(!window.fileOperationsBusy());QCOMPARE(catalog.entries().size(),1);QCOMPARE(catalog.entries().front().path,present.path);QVERIFY(QFile::exists(present.path));QVERIFY(!QFile::exists(gone.path));
        // Re-discovery keeps the separate favorite backup.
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
