#include "duplicate_dialog.h"
#include "catalog.h"
#include "theme.h"
#include <QApplication>
#include <QtTest>
#include <QAbstractButton>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QTextEdit>
#include <QFile>
#include <QListWidget>
#include <QMessageBox>
#include <QPointer>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTimer>
#include <QTreeWidget>
using namespace hdr;
class DuplicateDialogTests final:public QObject {
    Q_OBJECT
    static bool add(Catalog &catalog,const QString &path,const QByteArray &bytes){QFile file(path);if(!file.open(QIODevice::WriteOnly)||file.write(bytes)!=bytes.size())return false;file.close();Entry e;e.path=normalizedPath(path);e.displayPath=displayPathForFile(path);e.size=bytes.size();e.version=fileVersion(path);e.format="hdr";catalog.upsert({e});return true;}
private slots:
    void noImplicitDeletionAndConfirmationDefaultsNo(){
        QTemporaryDir temp;Catalog catalog(temp.filePath("db"));QVERIFY(catalog.open());
        const auto a=temp.filePath("First.HDR"),b=temp.filePath("Second.HDR");QVERIFY(add(catalog,a,"identical bytes"));QVERIFY(add(catalog,b,"identical bytes"));
        DuplicateDialog dialog(catalog);dialog.show();auto *groups=dialog.findChild<QListWidget*>("duplicateGroups");auto *members=dialog.findChild<QTreeWidget*>("duplicateMembers");auto *keep=dialog.findChild<QComboBox*>("duplicateKeepCombo");auto *clean=dialog.findChild<QPushButton*>("duplicatesCleanButton");QVERIFY(groups&&members&&keep&&clean);
        QTRY_COMPARE_WITH_TIMEOUT(groups->count(),1,10000);QVERIFY(!dialog.busy());QCOMPARE(members->topLevelItemCount(),2);QVERIFY(!clean->isEnabled());QCOMPARE(keep->currentIndex(),0);
        for(int i=0;i<2;++i)QCOMPARE(members->topLevelItem(i)->checkState(0),Qt::Unchecked);
        keep->setCurrentIndex(1);QVERIFY(!clean->isEnabled());QVERIFY(!(members->topLevelItem(0)->flags()&Qt::ItemIsUserCheckable));
        members->topLevelItem(1)->setCheckState(0,Qt::Checked);QVERIFY(clean->isEnabled());
        const auto screenshot=qEnvironmentVariable("HDRSHELF_DUPLICATE_SCREENSHOT");if(!screenshot.isEmpty())dialog.grab().save(screenshot);
        bool confirmedDefaultNo=false,pathsVisible=false;QTimer::singleShot(0,&dialog,[&]{auto *box=dialog.findChild<QDialog*>("duplicateCleanupConfirmation");if(!box)return;auto *buttons=box->findChild<QDialogButtonBox*>();auto *paths=box->findChild<QTextEdit*>("duplicateConfirmationPaths");if(!buttons||!paths)return;confirmedDefaultNo=buttons->button(QDialogButtonBox::No)->isDefault();pathsVisible=paths->toPlainText().contains("First.HDR")&&paths->toPlainText().contains("Second.HDR");buttons->button(QDialogButtonBox::No)->click();});clean->click();
        QVERIFY(confirmedDefaultNo);QVERIFY(pathsVisible);QVERIFY(QFile::exists(a));QVERIFY(QFile::exists(b));QVERIFY(!dialog.busy());
        keep->setCurrentIndex(2);QCOMPARE(members->topLevelItem(1)->checkState(0),Qt::Unchecked);QVERIFY(!clean->isEnabled());
    }
    void closeCancelsWithoutBlockingOrDeleting(){
        QTemporaryDir temp;Catalog catalog(temp.filePath("db"));QVERIFY(catalog.open());QByteArray bytes(1024*1024,'x');
        for(int i=0;i<12;++i)QVERIFY(add(catalog,temp.filePath(QString("%1.hdr").arg(i)),bytes));
        auto *dialog=new DuplicateDialog(catalog);QPointer<DuplicateDialog> guarded(dialog);dialog->setAttribute(Qt::WA_DeleteOnClose);dialog->show();
        // Process only the queued start; cancellation then awaits the worker asynchronously.
        dialog->findChild<QPushButton*>("duplicatesScanButton")->click();QVERIFY(dialog->busy());QElapsedTimer timer;timer.start();dialog->reject();QVERIFY(timer.elapsed()<1000);
        QTRY_VERIFY_WITH_TIMEOUT(guarded.isNull(),10000);for(int i=0;i<12;++i)QVERIFY(QFile::exists(temp.filePath(QString("%1.hdr").arg(i))));
    }
    void emptyCatalogCompletes(){
        QTemporaryDir temp;Catalog catalog(temp.filePath("db"));QVERIFY(catalog.open());DuplicateDialog dialog(catalog);dialog.show();
        auto *scan=dialog.findChild<QPushButton*>("duplicatesScanButton");QVERIFY(scan);QTest::qWait(100);QTRY_VERIFY_WITH_TIMEOUT(!dialog.busy(),10000);
        QCOMPARE(dialog.findChild<QListWidget*>("duplicateGroups")->count(),0);QVERIFY(!dialog.findChild<QPushButton*>("duplicatesCleanButton")->isEnabled());
    }
};
int main(int argc,char **argv){QApplication app(argc,argv);applyTheme(app);DuplicateDialogTests tests;return QTest::qExec(&tests,argc,argv);}
#include "test_duplicate_dialog.moc"
