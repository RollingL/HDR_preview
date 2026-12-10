#include "duplicate_dialog.h"
#include "catalog.h"
#include "cache_store.h"
#include "decode.h"
#include "theme.h"
#include "worker.h"
#include <QApplication>
#include <QtTest>
#include <QDialogButtonBox>
#include <QTextEdit>
#include <QFile>
#include <QDirIterator>
#include <QDir>
#include <QProgressBar>
#include <QImage>
#include <QLabel>
#include <QMenu>
#include <QJsonDocument>
#include <QPointer>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTimer>
#include <QTreeWidget>
#include <OpenImageIO/imageio.h>
using namespace hdr;
class DuplicateDialogTests final:public QObject {
    Q_OBJECT
    static bool add(Catalog &catalog,const QString &path,const QByteArray &bytes,const QString &cache={}){QFile file(path);if(!file.open(QIODevice::WriteOnly)||file.write(bytes)!=bytes.size())return false;file.close();Entry e;e.path=normalizedPath(path);e.displayPath=displayPathForFile(path);e.size=bytes.size();e.version=fileVersion(path);e.format="hdr";catalog.upsert({e});if(!cache.isEmpty()){DecodeService decoder(cache);QImage image(192,96,QImage::Format_RGB32);image.fill(QColor(76,118,160));if(!image.save(decoder.thumbnailPath(e)))return false;}return true;}
private slots:
    void openingRemainsIdleUntilExplicitStart(){
        QTemporaryDir temp;Catalog catalog(temp.filePath("db"));QVERIFY(catalog.open());
        const auto cache=temp.filePath("cache");
        QVERIFY(add(catalog,temp.filePath("A.HDR"),"identical source bytes"));QVERIFY(add(catalog,temp.filePath("B.HDR"),"identical source bytes"));
        const auto before=catalog.entries();QSignalSpy changes(&catalog,&Catalog::changed);
        DuplicateDialog dialog(catalog,cache);
        auto cacheFiles=[&]{QStringList paths;QDirIterator it(cache,QDir::Files,QDirIterator::Subdirectories);while(it.hasNext())paths<<it.next();paths.sort();return paths;};
        const auto initialCache=cacheFiles();dialog.show();
        auto *scan=dialog.findChild<QPushButton*>("duplicatesScanButton"),*cancel=dialog.findChild<QPushButton*>("duplicatesCancelButton"),*clean=dialog.findChild<QPushButton*>("duplicatesCleanButton");
        auto *tree=dialog.findChild<QTreeWidget*>("duplicateGroups");auto *status=dialog.findChild<QLabel*>("duplicateStatus");QVERIFY(scan&&cancel&&clean&&tree&&status);
        QVERIFY(!dialog.busy());QVERIFY(scan->isEnabled());QCOMPARE(scan->text(),QString("开始查重"));QVERIFY(!cancel->isEnabled());QVERIFY(!clean->isEnabled());
        const QString initialStatus=status->text();QVERIFY(initialStatus.contains("尚未开始"));
        // Give queued startup callbacks and potential decoder deliveries time to run.
        QTest::qWait(300);QVERIFY(!dialog.busy());QCOMPARE(tree->topLevelItemCount(),0);QCOMPARE(status->text(),initialStatus);QCOMPARE(changes.size(),0);QCOMPARE(cacheFiles(),initialCache);
        const auto after=catalog.entries();QCOMPARE(after.size(),before.size());
        for(int i=0;i<before.size();++i){QCOMPARE(after[i].path,before[i].path);QCOMPARE(after[i].version,before[i].version);QCOMPARE(after[i].status,before[i].status);QCOMPARE(after[i].width,before[i].width);QCOMPARE(after[i].error,before[i].error);QCOMPARE(fileVersion(before[i].path),before[i].version);}
        QCOMPARE(dialog.findChild<QProgressBar*>()->value(),0);
        // Starting remains functional and enters a real task synchronously.
        QTest::mouseClick(scan,Qt::LeftButton);QVERIFY(dialog.busy());QCOMPARE(scan->text(),QString("重新查重"));
        QTRY_COMPARE_WITH_TIMEOUT(tree->topLevelItemCount(),1,10000);
    }
    void allGroupsThumbnailsAndDefaultCancel(){
        QTemporaryDir temp;Catalog catalog(temp.filePath("db"));QVERIFY(catalog.open());const auto cache=temp.filePath("cache");
        const auto a=temp.filePath("First.HDR"),b=temp.filePath("Second.HDR"),c=temp.filePath("Third.HDR"),d=temp.filePath("Fourth.HDR");QVERIFY(add(catalog,a,"identical bytes",cache));QVERIFY(add(catalog,b,"identical bytes",cache));QVERIFY(add(catalog,c,"another equal size",cache));QVERIFY(add(catalog,d,"another equal size",cache));
        DuplicateDialog dialog(catalog,cache);dialog.show();dialog.findChild<QPushButton*>("duplicatesScanButton")->click();auto *tree=dialog.findChild<QTreeWidget*>("duplicateGroups");auto *clean=dialog.findChild<QPushButton*>("duplicatesCleanButton");QVERIFY(tree&&clean);QCOMPARE(dialog.windowTitle(),QString("文件查重"));
        QTRY_COMPARE_WITH_TIMEOUT(tree->topLevelItemCount(),2,10000);QVERIFY(!dialog.busy());QVERIFY(!clean->isEnabled());
        for(int g=0;g<2;++g){auto *group=tree->topLevelItem(g);QVERIFY(group->isExpanded());QCOMPARE(group->childCount(),2);for(int m=0;m<2;++m){auto *item=group->child(m);QCOMPARE(item->checkState(0),Qt::Unchecked);QVERIFY(item->text(1).endsWith(".HDR"));QVERIFY(item->toolTip(1).contains(temp.path()));}}
        QTRY_VERIFY(dialog.property("thumbnailCacheEntries").toInt()>0);
        tree->topLevelItem(0)->child(0)->setCheckState(0,Qt::Checked);tree->topLevelItem(1)->child(0)->setCheckState(0,Qt::Checked);QVERIFY(clean->isEnabled());
        const auto screenshot=qEnvironmentVariable("HDRSHELF_DUPLICATE_SCREENSHOT");if(!screenshot.isEmpty())dialog.grab().save(screenshot);
        bool defaultCancel=false,allPaths=false;QTimer::singleShot(0,&dialog,[&]{auto *box=dialog.findChild<QDialog*>("duplicateCleanupConfirmation");if(!box)return;auto *buttons=box->findChild<QDialogButtonBox*>();auto *paths=box->findChild<QTextEdit*>("duplicateConfirmationPaths");if(!buttons||!paths)return;defaultCancel=buttons->button(QDialogButtonBox::No)->isDefault();const auto text=paths->toPlainText();allPaths=text.contains("First.HDR")&&text.contains("Second.HDR")&&text.contains("Third.HDR")&&text.contains("Fourth.HDR");buttons->button(QDialogButtonBox::No)->click();});clean->click();
        QVERIFY(defaultCancel);QVERIFY(allPaths);for(const auto &p:{a,b,c,d})QVERIFY(QFile::exists(p));QVERIFY(!dialog.busy());
        tree->topLevelItem(0)->child(1)->setCheckState(0,Qt::Checked);QVERIFY(!clean->isEnabled());QVERIFY(dialog.findChild<QLabel*>("duplicateSelectionHint")->text().contains("至少保留"));
    }
    void contextMenuChecksSingleAndSelectedBatch(){
        QTemporaryDir temp;Catalog catalog(temp.filePath("db"));QVERIFY(catalog.open());const auto cache=temp.filePath("cache");
        QVERIFY(add(catalog,temp.filePath("A.HDR"),"first pair",cache));QVERIFY(add(catalog,temp.filePath("B.HDR"),"first pair",cache));QVERIFY(add(catalog,temp.filePath("C.HDR"),"second pair bytes",cache));QVERIFY(add(catalog,temp.filePath("D.HDR"),"second pair bytes",cache));
        DuplicateDialog dialog(catalog,cache);dialog.show();dialog.findChild<QPushButton*>("duplicatesScanButton")->click();auto *tree=dialog.findChild<QTreeWidget*>("duplicateGroups");QTRY_COMPARE_WITH_TIMEOUT(tree->topLevelItemCount(),2,10000);QVERIFY(!dialog.findChild<QTextEdit*>());QVERIFY(!dialog.findChild<QPushButton*>("duplicateDetailsButton")->isVisible());
        auto invoke=[&](QTreeWidgetItem *item,const char *name,bool enabled=true){tree->scrollToItem(item);bool observed=false;QTimer::singleShot(0,&dialog,[&]{auto *menu=qobject_cast<QMenu*>(QApplication::activePopupWidget());if(!menu)return;auto *action=menu->findChild<QAction*>(name);if(!action){menu->close();return;}observed=action->isEnabled()==enabled;if(enabled){menu->setActiveAction(action);QTest::keyClick(menu,Qt::Key_Return);}else QTest::keyClick(menu,Qt::Key_Escape);});QMetaObject::invokeMethod(tree,"customContextMenuRequested",Qt::DirectConnection,Q_ARG(QPoint,tree->visualItemRect(item).center()));return observed;};
        auto *first=tree->topLevelItem(0)->child(0),*second=tree->topLevelItem(0)->child(1),*third=tree->topLevelItem(1)->child(0);
        tree->clearSelection();first->setSelected(true);second->setSelected(true);QVERIFY(invoke(first,"duplicateCheckAction"));QCOMPARE(first->checkState(0),Qt::Checked);QCOMPARE(second->checkState(0),Qt::Checked);QCOMPARE(tree->selectedItems().size(),2);QVERIFY(!dialog.findChild<QPushButton*>("duplicatesCleanButton")->isEnabled());
        QVERIFY(invoke(first,"duplicateUncheckAction"));QCOMPARE(first->checkState(0),Qt::Unchecked);QCOMPARE(second->checkState(0),Qt::Unchecked);
        QVERIFY(invoke(third,"duplicateCheckAction"));QCOMPARE(tree->selectedItems().size(),1);QVERIFY(third->isSelected());QCOMPARE(third->checkState(0),Qt::Checked);QCOMPARE(first->checkState(0),Qt::Unchecked);QVERIFY(dialog.findChild<QPushButton*>("duplicatesCleanButton")->isEnabled());
        // A non-checkable member (the UI representation of a hard link) cannot be enabled by the menu.
        first->setFlags(first->flags()&~Qt::ItemIsUserCheckable);QVERIFY(invoke(first,"duplicateCheckAction",false));QCOMPARE(first->checkState(0),Qt::Unchecked);
        const auto before=third->checkState(0);QMetaObject::invokeMethod(tree,"customContextMenuRequested",Qt::DirectConnection,Q_ARG(QPoint,tree->visualItemRect(tree->topLevelItem(1)).center()));QCOMPARE(third->checkState(0),before);QVERIFY(!QApplication::activePopupWidget());
    }
    void cleanupAcrossGroupsUpdatesCatalog_data(){QTest::addColumn<bool>("partialFailure");QTest::newRow("both_groups_succeed")<<false;QTest::newRow("one_group_fails")<<true;}
    void cleanupAcrossGroupsUpdatesCatalog(){
        QFETCH(bool,partialFailure);QTemporaryDir temp;Catalog catalog(temp.filePath("db"));QVERIFY(catalog.open());const auto root=temp.filePath("HDRShelf-cache-v1");QVERIFY(CacheStore::prepare(root));const auto cache=CacheStore::thumbnails(root);
        QVERIFY(add(catalog,temp.filePath("A.HDR"),"first duplicate",cache));QVERIFY(add(catalog,temp.filePath("B.HDR"),"first duplicate",cache));QVERIFY(add(catalog,temp.filePath("C.HDR"),"second duplicate payload",cache));QVERIFY(add(catalog,temp.filePath("D.HDR"),"second duplicate payload",cache));catalog.setFavorites(catalog.entries(),true);
        QHash<QString,QString> thumbnails;for(const auto &entry:catalog.entries())thumbnails.insert(entry.path,cache+"/"+cacheKey(entry.path,entry.version)+".png");
        const auto failed=std::make_shared<QString>();DuplicateTrash trash=[failed](const QString &path,QString *error){if(path==*failed){if(error)*error="injected recycle failure";return false;}if(QFile::rename(path,path+".recycled"))return true;if(error)*error="temporary fixture rename failed";return false;};
        DuplicateDialog dialog(catalog,cache,nullptr,trash);dialog.show();dialog.findChild<QPushButton*>("duplicatesScanButton")->click();auto *tree=dialog.findChild<QTreeWidget*>("duplicateGroups");QTRY_COMPARE_WITH_TIMEOUT(tree->topLevelItemCount(),2,10000);
        QStringList selected,retained;for(int g=0;g<2;++g){auto *group=tree->topLevelItem(g);selected<<normalizedPath(group->child(0)->toolTip(1));retained<<normalizedPath(group->child(1)->toolTip(1));group->child(0)->setCheckState(0,Qt::Checked);}if(partialFailure)*failed=selected.last();
        bool accepted=false;QTimer::singleShot(0,&dialog,[&]{auto *confirm=dialog.findChild<QDialog*>("duplicateCleanupConfirmation");if(!confirm)return;auto *buttons=confirm->findChild<QDialogButtonBox*>();if(!buttons)return;accepted=true;buttons->button(QDialogButtonBox::Yes)->click();});dialog.findChild<QPushButton*>("duplicatesCleanButton")->click();QVERIFY(accepted);
        QTRY_VERIFY_WITH_TIMEOUT(!dialog.busy(),10000);QCOMPARE(tree->topLevelItemCount(),0);QCOMPARE(catalog.entries().size(),partialFailure?3:2);
        QStringList indexed;for(const auto &entry:catalog.entries()){indexed<<entry.path;QVERIFY(entry.favorite);QVERIFY(entry.status!="missing");}
        for(const auto &path:retained){QVERIFY(QFile::exists(path));QVERIFY(indexed.contains(path));QVERIFY(QFile::exists(thumbnails.value(path)));}
        for(const auto &path:selected){if(path==*failed){QVERIFY(QFile::exists(path));QVERIFY(!QFile::exists(path+".recycled"));QVERIFY(indexed.contains(path));QVERIFY(QFile::exists(thumbnails.value(path)));}else{QVERIFY(!QFile::exists(path));QVERIFY(QFile::exists(path+".recycled"));QVERIFY(!indexed.contains(path));QVERIFY(!QFile::exists(thumbnails.value(path)));}}
        QFile backup(catalog.directory()+"/favorites.json");QVERIFY(backup.open(QIODevice::ReadOnly));const auto favorites=QJsonDocument::fromJson(backup.readAll()).object();for(const auto &path:selected)QVERIFY(favorites.value(path).toBool());for(const auto &path:retained)QVERIFY(favorites.value(path).toBool());
        QVERIFY(!dialog.findChild<QTextEdit*>("duplicateLog"));
        auto *details=dialog.findChild<QPushButton*>("duplicateDetailsButton");QVERIFY(details&&details->isVisible());QString detailText;QTimer::singleShot(0,&dialog,[&]{auto *popup=dialog.findChild<QDialog*>("duplicateDetailsDialog");if(!popup)return;auto *text=popup->findChild<QTextEdit*>("duplicateDetailsText");if(text)detailText=text->toPlainText();popup->accept();});details->click();QVERIFY(!detailText.isEmpty());if(partialFailure){QVERIFY(detailText.contains("injected recycle failure"));QVERIFY(dialog.findChild<QLabel*>("duplicateStatus")->text().contains("失败 1 组"));}
        dialog.findChild<QPushButton*>("duplicatesScanButton")->click();QTRY_VERIFY_WITH_TIMEOUT(!dialog.busy(),10000);QVERIFY(!details->isVisible());
    }
    void cleanupCacheFailureKeepsIndex(){
        QTemporaryDir temp;Catalog catalog(temp.filePath("db"));QVERIFY(catalog.open());
        const auto root=temp.filePath("HDRShelf-cache-v1");QVERIFY(CacheStore::prepare(root));const auto cache=CacheStore::thumbnails(root);
        QVERIFY(add(catalog,temp.filePath("A.HDR"),"same bytes",cache));QVERIFY(add(catalog,temp.filePath("B.HDR"),"same bytes",cache));
        DuplicateDialog dialog(catalog,cache,nullptr,[](const QString &path,QString *){return QFile::rename(path,path+".recycled");});dialog.show();dialog.findChild<QPushButton*>("duplicatesScanButton")->click();
        auto *tree=dialog.findChild<QTreeWidget*>("duplicateGroups");QTRY_COMPARE_WITH_TIMEOUT(tree->topLevelItemCount(),1,10000);
        auto *selected=tree->topLevelItem(0)->child(0);const auto path=normalizedPath(selected->toolTip(1));const auto retained=normalizedPath(tree->topLevelItem(0)->child(1)->toolTip(1));
        const auto png=cache+"/"+cacheKey(path,fileVersion(path))+".png";QVERIFY(QFile::remove(png));QVERIFY(QDir().mkdir(png));
        selected->setCheckState(0,Qt::Checked);QTimer::singleShot(0,&dialog,[&]{auto *confirm=dialog.findChild<QDialog*>("duplicateCleanupConfirmation");if(confirm)confirm->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Yes)->click();});dialog.findChild<QPushButton*>("duplicatesCleanButton")->click();
        QTRY_VERIFY_WITH_TIMEOUT(!dialog.busy(),10000);QVERIFY(QFile::exists(path+".recycled"));QVERIFY(!QFile::exists(path));QVERIFY(QFile::exists(retained));QVERIFY(QFileInfo(png).isDir());QCOMPARE(catalog.entries().size(),2);
        QString log;QTimer::singleShot(0,&dialog,[&]{auto *popup=dialog.findChild<QDialog*>("duplicateDetailsDialog");if(popup){log=popup->findChild<QTextEdit*>("duplicateDetailsText")->toPlainText();popup->accept();}});dialog.findChild<QPushButton*>("duplicateDetailsButton")->click();QVERIFY(log.contains("已移入回收站"));QVERIFY(log.contains("缓存清理失败"));
    }
    void missingThumbnailsGeneratedInWorkers_data(){QTest::addColumn<bool>("corrupt");QTest::newRow("missing")<<false;QTest::newRow("corrupt")<<true;}
    void missingThumbnailsGeneratedInWorkers(){
        QFETCH(bool,corrupt);
        QTemporaryDir temp;Catalog catalog(temp.filePath("db"));QVERIFY(catalog.open());const auto path=temp.filePath("Original.HDR");auto output=OIIO::ImageOutput::create(path.toStdString());QVERIFY(output);OIIO::ImageSpec spec(4,2,3,OIIO::TypeDesc::FLOAT);QVERIFY(output->open(path.toStdString(),spec));QVector<float> pixels(24,.5f);QVERIFY(output->write_image(OIIO::TypeDesc::FLOAT,pixels.constData()));QVERIFY(output->close());QFile source(path);QVERIFY(source.open(QIODevice::ReadOnly));const auto bytes=source.readAll();source.close();QVERIFY(add(catalog,path,bytes));QVERIFY(add(catalog,temp.filePath("Copy.HDR"),bytes));
        const auto cache=temp.filePath("cache");if(corrupt){QVERIFY(QDir().mkpath(cache));for(const auto &entry:catalog.entries()){QFile png(cache+"/"+cacheKey(entry.path,entry.version)+".png");QVERIFY(png.open(QIODevice::WriteOnly));QCOMPARE(png.write("broken PNG"),qint64(10));}}DuplicateDialog dialog(catalog,cache);dialog.show();dialog.findChild<QPushButton*>("duplicatesScanButton")->click();auto ready=[&]{const auto entries=catalog.entries();return entries.size()==2&&entries[0].status=="ready"&&entries[1].status=="ready";};QTRY_VERIFY_WITH_TIMEOUT(ready(),20000);DecodeService reader(cache);for(const auto &entry:catalog.entries()){QCOMPARE(entry.width,4);QVERIFY(!QImage(reader.thumbnailPath(entry)).isNull());}QVERIFY(QFile::exists(path));
    }
    void closeButtonEmitsFinished(){
        QTemporaryDir temp;Catalog catalog(temp.filePath("db"));QVERIFY(catalog.open());QWidget host;DuplicateDialog dialog(catalog,temp.filePath("cache"),&host);dialog.show();QVERIFY(dialog.isWindow());QCOMPARE(dialog.findChild<QPushButton*>("duplicatesBackButton")->text(),QString("关闭"));QSignalSpy finished(&dialog,&QDialog::finished);dialog.findChild<QPushButton*>("duplicatesScanButton")->click();QTest::qWait(100);QTRY_VERIFY(!dialog.busy());dialog.findChild<QPushButton*>("duplicatesBackButton")->click();QTRY_COMPARE(finished.count(),1);
    }
    void closeCancelsWithoutBlockingOrDeleting(){
        QTemporaryDir temp;Catalog catalog(temp.filePath("db"));QVERIFY(catalog.open());QByteArray bytes(1024*1024,'x');for(int i=0;i<12;++i)QVERIFY(add(catalog,temp.filePath(QString("%1.hdr").arg(i)),bytes));
        auto *dialog=new DuplicateDialog(catalog,temp.filePath("cache"));QPointer<DuplicateDialog> guarded(dialog);dialog->setAttribute(Qt::WA_DeleteOnClose);dialog->show();dialog->findChild<QPushButton*>("duplicatesScanButton")->click();QVERIFY(dialog->busy());QElapsedTimer timer;timer.start();dialog->reject();QVERIFY(timer.elapsed()<1000);QTRY_VERIFY_WITH_TIMEOUT(guarded.isNull(),10000);for(int i=0;i<12;++i)QVERIFY(QFile::exists(temp.filePath(QString("%1.hdr").arg(i))));
    }
    void emptyCatalogCompletes(){QTemporaryDir temp;Catalog catalog(temp.filePath("db"));QVERIFY(catalog.open());DuplicateDialog dialog(catalog,temp.filePath("cache"));dialog.show();dialog.findChild<QPushButton*>("duplicatesScanButton")->click();QTest::qWait(100);QTRY_VERIFY_WITH_TIMEOUT(!dialog.busy(),10000);QCOMPARE(dialog.findChild<QTreeWidget*>("duplicateGroups")->topLevelItemCount(),0);QVERIFY(!dialog.findChild<QPushButton*>("duplicatesCleanButton")->isEnabled());}
};
int main(int argc,char **argv){if(argc==4&&QString::fromLocal8Bit(argv[1])=="--decode"){QCoreApplication app(argc,argv);return runWorker(app.arguments()[2],app.arguments()[3]);}QApplication app(argc,argv);applyTheme(app);DuplicateDialogTests tests;return QTest::qExec(&tests,argc,argv);}
#include "test_duplicate_dialog.moc"
