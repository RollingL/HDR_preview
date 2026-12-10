#include "cache_settings.h"
#include "cache_store.h"
#include "gallery.h"
#include "gallery_shell.h"
#include "theme.h"
#include "ui_tokens.h"
#include "preview.h"
#include "catalog.h"
#include "decode.h"
#include "worker.h"
#include <QtTest>
#include <QApplication>
#include <QClipboard>
#include <QMimeData>
#include <QAbstractButton>
#include <QToolButton>
#include <QWheelEvent>
#include <QComboBox>
#include <QLineEdit>
#include <QListView>
#include <QCheckBox>
#include <QSlider>
#include <QScrollBar>
#include <QTreeWidget>
#include <QPushButton>
#include <QTemporaryDir>
#include <QDir>
#include <QFile>
#include <QElapsedTimer>
#include <QProcess>
#include <QRegularExpression>
#include <filesystem>
#include <functional>
#include <algorithm>
#include <QSettings>
#include <QSaveFile>
#include <QMenu>
#include <QMessageBox>
#include <QLabel>
#include <QTextEdit>
#include <QStyleHints>
#include <QScrollArea>
#include "scan.h"
#include <QTreeWidgetItemIterator>
#include <QScopeGuard>
#include <OpenImageIO/imageio.h>
using namespace hdr;
static void setTestScheme(Qt::ColorScheme scheme) {
    setThemeMode(ThemeMode::System);auto *hints=QGuiApplication::styleHints();hints->setColorScheme(scheme);
    if(scheme!=Qt::ColorScheme::Unknown&&hints->colorScheme()!=scheme){
        qInfo()<<"Headless platform: simulate the system colorSchemeChanged notification";
        QMetaObject::invokeMethod(hints,"colorSchemeChanged",Qt::DirectConnection,Q_ARG(Qt::ColorScheme,scheme));
    }
}
class GalleryTests final : public QObject {
    Q_OBJECT
    static Entry add(Catalog &catalog, DecodeService &decoder, const QString &path, int width, bool favorite=false) {
        QFile f(path); if(!f.open(QIODevice::WriteOnly)) return {};
        f.write("cached gallery fixture"); f.close();
        Entry e; e.path=normalizedPath(path); e.version=fileVersion(e.path); e.format=QFileInfo(path).suffix(); e.size=f.size();
        catalog.upsert({e}); DecodeResult result;result.path=e.path;result.version=e.version;
        result.metadata={{"width",width},{"height",width/2},{"channels",3},{"color","linear Rec.709"}};
        catalog.decoded(result); if(favorite)catalog.setFavorites({e},true);
        QImage thumbnail(64,32,QImage::Format_RGB32);thumbnail.fill(Qt::darkCyan);thumbnail.save(decoder.thumbnailPath(e));
        return e;
    }
    static bool solidHdr(const QString &path,int width,bool red) {
        QSaveFile file(path);
        const auto pixel=QByteArray::fromHex(red?"cc100081":"10cc0081");
        const auto bytes=QByteArray("#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 2 +X ")+QByteArray::number(width)+'\n'+pixel.repeated(width*2);
        return file.open(QIODevice::WriteOnly)&&file.write(bytes)==bytes.size()&&file.commit();
    }
private slots:
    void initTestCase() { qRegisterMetaType<Entries>(); qRegisterMetaType<DecodeResult>(); }
    void unchangedFilterSettingsKeepLayoutAndDynamicUpdates() {
        QTemporaryDir tmp;DecodeService decoder(tmp.filePath("cache"));GalleryModel model(decoder);GalleryFilter proxy;
        Entry a,b,c;a.path="/library/alpha.hdr";b.path="/library/beta.hdr";c.path="/library/gamma.hdr";
        a.size=1;b.size=2;c.size=3;a.status=b.status=c.status="ready";
        model.setEntries({c,a,b});proxy.setSourceModel(&model);
        proxy.setSort(GalleryFilter::Name,Qt::AscendingOrder);
        proxy.setRecent({},false);proxy.setFilters("","","",0,false,1);
        QCOMPARE(proxy.index(0,0).data().toString(),QString("alpha.hdr"));QCOMPARE(proxy.rowCount(),3);
        QSignalSpy layouts(&proxy,&QAbstractItemModel::layoutChanged),resets(&proxy,&QAbstractItemModel::modelReset);
        for(int i=0;i<3;++i){proxy.setSort(GalleryFilter::Name,Qt::AscendingOrder);proxy.setRecent({},false);proxy.setFilters("  ","","",0,false,1);}
        QCOMPARE(layouts.size(),0);QCOMPARE(resets.size(),0);
        b.status="offline";model.setEntries({c,a,b});QCOMPARE(proxy.rowCount(),2);
        proxy.setFilters("alpha.hdr","","",0,false,1);QCOMPARE(proxy.rowCount(),1);QCOMPARE(proxy.index(0,0).data().toString(),QString("alpha.hdr"));
        proxy.setFilters("","","",0,false,0);proxy.setSort(GalleryFilter::Size,Qt::DescendingOrder);
        QCOMPARE(proxy.rowCount(),3);QCOMPARE(proxy.index(0,0).data().toString(),QString("gamma.hdr"));
        a.size=4;model.setEntries({c,a,b});QCOMPARE(proxy.index(0,0).data().toString(),QString("alpha.hdr"));
    }
    void repeatedRecentSettingsKeepRecencyAndRestoreNormalOrder() {
        QTemporaryDir tmp;DecodeService decoder(tmp.filePath("cache"));GalleryModel model(decoder);GalleryFilter proxy;
        Entry a,b,c;a.path="/library/alpha.hdr";b.path="/library/beta.hdr";c.path="/library/gamma.hdr";
        model.setEntries({a,b,c});proxy.setSourceModel(&model);proxy.setSort(GalleryFilter::Name,Qt::DescendingOrder);
        QCOMPARE(proxy.index(0,0).data().toString(),QString("gamma.hdr"));
        const QStringList recent{b.path,a.path,c.path};proxy.setRecent(recent,true);
        QCOMPARE(proxy.index(0,0).data().toString(),QString("beta.hdr"));
        QSignalSpy layouts(&proxy,&QAbstractItemModel::layoutChanged);
        for(int i=0;i<3;++i){proxy.setSort(GalleryFilter::Name,Qt::DescendingOrder);proxy.setRecent(recent,true);proxy.setFilters("","","",0,false,0);}
        QCOMPARE(layouts.size(),0);QCOMPARE(proxy.index(0,0).data().toString(),QString("beta.hdr"));
        proxy.setRecent({a.path,c.path},true);QCOMPARE(proxy.rowCount(),2);QCOMPARE(proxy.index(0,0).data().toString(),QString("alpha.hdr"));
        proxy.setSort(GalleryFilter::Name,Qt::DescendingOrder);proxy.setRecent({a.path,c.path},false);
        QCOMPARE(proxy.rowCount(),3);QCOMPARE(proxy.index(0,0).data().toString(),QString("gamma.hdr"));
    }
    void redesignedNavigationLayoutAndInspector() {
        QTemporaryDir tmp;Catalog catalog(tmp.filePath("data"));QVERIFY(catalog.open());
        const auto root=tmp.filePath("素材库");QVERIFY(QDir().mkpath(root));catalog.addRoot(root);
        DecodeService decoder(tmp.filePath("cache"));auto first=add(catalog,decoder,root+"/forest.hdr",2048,true);
        add(catalog,decoder,root+"/studio.hdr",4096);add(catalog,decoder,root+"/sunset.exr",8192);catalog.recordPreview(first.path);
        GalleryWindow window(catalog,decoder);window.setReadingPaused(true);window.show();
        auto *view=window.findChild<QListView*>("galleryView");auto *slider=window.findChild<QSlider*>("thumbnailSize");
        auto *all=window.findChild<QPushButton*>("allMaterialsButton"),*favorites=window.findChild<QPushButton*>("favoritesNavButton"),*recent=window.findChild<QPushButton*>("recentButton");
        favorites->click();QCOMPARE(view->model()->rowCount(),1);QVERIFY(favorites->isChecked());QVERIFY(!all->isChecked());
        favorites->click();QCOMPARE(view->model()->rowCount(),3);QVERIFY(all->isChecked());
        favorites->click();recent->click();QVERIFY(recent->isChecked());QVERIFY(!favorites->isChecked());all->click();
        const auto i=view->model()->index(0,0);QTRY_VERIFY(view->visualRect(i).isValid());
        QTest::mouseClick(view->viewport(),Qt::LeftButton,Qt::NoModifier,view->visualRect(i).topLeft()+QPoint(20,20));QCOMPARE(view->selectionModel()->selectedIndexes().size(),1);
        const auto j=view->model()->index(1,0);QTest::mouseClick(view->viewport(),Qt::LeftButton,Qt::NoModifier,view->visualRect(j).topLeft()+QPoint(20,20));QCOMPARE(view->selectionModel()->selectedIndexes().size(),2);
        window.findChild<QToolButton*>("listModeButton")->click();QCOMPARE(view->viewMode(),QListView::ListMode);QCOMPARE(view->selectionModel()->selectedIndexes().size(),2);
        window.findChild<QToolButton*>("gridModeButton")->click();QCOMPARE(view->viewMode(),QListView::IconMode);QCOMPARE(view->selectionModel()->selectedIndexes().size(),2);
        view->selectionModel()->select(i,QItemSelectionModel::ClearAndSelect);QCOMPARE(window.findChild<QLabel*>("inspectorName")->text(),QString("forest.hdr"));
        for(auto *tool:window.findChildren<QToolButton*>())if(!tool->objectName().isEmpty()&&!tool->objectName().startsWith("qt_"))QVERIFY2(!tool->icon().isNull(),qPrintable(tool->objectName()));
        window.resize(1672,940);slider->setValue(288);QTest::qWait(150);
        const QRect firstCard=view->visualRect(view->model()->index(0,0)),secondCard=view->visualRect(view->model()->index(1,0)),thirdCard=view->visualRect(view->model()->index(2,0));
        QCOMPARE(firstCard.top(),secondCard.top());QCOMPARE(firstCard.top(),thirdCard.top());QVERIFY(thirdCard.right()<view->viewport()->width());
        const auto capture=qEnvironmentVariable("HDRSHELF_UI_CAPTURE");
        for(const QSize viewport:{QSize(1672,940),QSize(1280,800),QSize(960,680)}){
            window.resize(viewport);slider->setValue(viewport.width()==960?320:272);QTest::qWait(150);
            auto *path=window.findChild<QLabel*>("inspectorPath");QVERIFY(path);QVERIFY(path->height()>=path->heightForWidth(path->width()));
            QVERIFY(view->gridSize().width()<=view->viewport()->width());QVERIFY(!view->horizontalScrollBar()->isVisible());
            const auto buttons=window.centralWidget()->findChildren<QAbstractButton*>();
            for(auto *button:buttons)if(button->isVisible()&&button->objectName()!="qt_scrollarea_viewport"){
                const QRect bounds(button->mapTo(&window,QPoint()),button->size());QVERIFY2(window.rect().contains(bounds),qPrintable(button->objectName()+" "+QString::number(bounds.right())));
            }
            if(!capture.isEmpty())window.grab().save(capture+QString("/gallery-%1.png").arg(viewport.width()));
        }
        if(!capture.isEmpty()){
            window.resize(1672,940);window.findChild<QToolButton*>("listModeButton")->click();QTest::qWait(100);window.grab().save(capture+"/list.png");
            window.findChild<QLineEdit*>("searchEdit")->setText("no-match");QTest::qWait(200);window.grab().save(capture+"/empty.png");
        }
        QVERIFY(QFile::exists(first.path));
    }
    void switchingViewsKeepsCopyDragAndBusyProtection() {
        QTemporaryDir tmp;Catalog catalog(tmp.filePath("data"));QVERIFY(catalog.open());DecodeService decoder(tmp.filePath("cache"));
        auto entry=add(catalog,decoder,tmp.filePath("Mixed Case 素材.hdr"),2048);entry.displayPath=displayPathForFile(tmp.filePath("Mixed Case 素材.hdr"));catalog.upsert({entry});
        auto second=add(catalog,decoder,tmp.filePath("Second 素材.exr"),4096);second.displayPath=displayPathForFile(tmp.filePath("Second 素材.exr"));catalog.upsert({second});
        GalleryWindow window(catalog,decoder);window.setReadingPaused(true);window.show();
        auto *view=window.findChild<QListView*>("galleryView");QVERIFY(view);
        for(bool busy:{false,true,false}) {
            window.setFileOperationsBusy(busy);
            for(const auto *name:{"listModeButton","gridModeButton","listModeButton","gridModeButton"}) {
                window.findChild<QToolButton*>(name)->click();
                QCOMPARE(view->dragEnabled(),!busy);QCOMPARE(view->dragDropMode(),busy?QAbstractItemView::NoDragDrop:QAbstractItemView::DragOnly);
                QCOMPARE(view->defaultDropAction(),Qt::CopyAction);QCOMPARE(view->model()->supportedDragActions(),Qt::DropActions(Qt::CopyAction));
                QVERIFY(!view->acceptDrops());QVERIFY(!view->viewport()->acceptDrops());QCOMPARE(view->movement(),QListView::Static);
                view->selectAll();
                std::unique_ptr<QMimeData> mime(view->model()->mimeData(view->selectionModel()->selectedIndexes()));
                QCOMPARE(mime->urls().size(),2);QVERIFY(mime->urls().contains(QUrl::fromLocalFile(entry.displayPath)));QVERIFY(mime->urls().contains(QUrl::fromLocalFile(second.displayPath)));
                QVERIFY(QFile::exists(entry.path));QVERIFY(QFile::exists(second.path));
            }
        }
    }
    void refinedToolbarSelectionAndLongPath() {
        QTemporaryDir tmp;Catalog catalog(tmp.filePath("data"));QVERIFY(catalog.open());
        const QString root=tmp.filePath("material-library/long-folder-for-path-elision/真实中文子目录/nested-material-collection");QVERIFY(QDir().mkpath(root));catalog.addRoot(root);
        DecodeService decoder(tmp.filePath("cache"));const auto entry=add(catalog,decoder,root+"/long-filename-for-inspector-path-and-clipboard-validation.hdr",4096);
        GalleryWindow window(catalog,decoder);window.setReadingPaused(true);window.resize(1672,940);window.show();
        auto *view=window.findChild<QListView*>("galleryView");QVERIFY(view);
        QList<QPushButton*> batch;
        for(const auto *name:{"favoriteButton","unfavoriteButton","retryButton"}){auto *button=window.findChild<QPushButton*>(name);QVERIFY(button);batch<<button;QTRY_VERIFY(button->isVisible());QVERIFY(!button->isEnabled());}
        const auto first=view->model()->index(0,0);view->selectionModel()->setCurrentIndex(first,QItemSelectionModel::ClearAndSelect);
        for(auto *button:batch){QVERIFY(button->isVisible());QVERIFY(button->isEnabled());}
        auto *path=window.findChild<QLabel*>("inspectorPath");auto *copy=window.findChild<QToolButton*>("inspectorCopyButton");QVERIFY(path&&copy);
        QTRY_VERIFY(path->isVisible());QCOMPARE(path->text(),entryDisplayPath(entry));QCOMPARE(path->toolTip(),entryDisplayPath(entry));QVERIFY(!path->wordWrap());
        QVERIFY(path->fontMetrics().horizontalAdvance(path->text())>path->width());
        const QString elided=path->fontMetrics().elidedText(path->text(),Qt::ElideMiddle,path->width());QVERIFY(elided!=path->text());QVERIFY(path->fontMetrics().horizontalAdvance(elided)<=path->width());
        QApplication::clipboard()->setText("sentinel");copy->click();QCOMPARE(QApplication::clipboard()->text(),QDir::toNativeSeparators(entryDisplayPath(entry)));
        auto bounds=[&](QWidget *widget){return QRect(widget->mapTo(&window,QPoint()),widget->size());};
        auto *addButton=window.findChild<QPushButton*>("addFolderButton");auto *format=window.findChild<QComboBox*>("formatFilter");auto *sort=window.findChild<QComboBox*>("sortCombo");auto *summary=window.findChild<QLabel*>("selectionSummary");QVERIFY(addButton&&format&&sort&&summary);
        QTest::qWait(120);
        for(auto *chip:window.findChildren<QLabel*>())if(chip->objectName()=="formatChip"||chip->objectName()=="metadataChip"){
            QVERIFY(chip->isVisible());QVERIFY(!chip->text().isEmpty());
            QVERIFY2(chip->width()>=chip->fontMetrics().horizontalAdvance(chip->text())+2*chip->margin(),qPrintable(chip->objectName()+" must retain its natural text width"));
        }
        QVERIFY(bounds(addButton).bottom()<bounds(format).top());
        QVERIFY(qAbs(bounds(format).center().y()-bounds(sort).center().y())<=4);
        QVERIFY(bounds(format).bottom()<bounds(summary).top());
        for(auto *button:batch){QVERIFY2(qAbs(bounds(button).center().y()-bounds(summary).center().y())<=4,qPrintable(QString("%1 centerY=%2 summary centerY=%3").arg(button->objectName()).arg(bounds(button).center().y()).arg(bounds(summary).center().y())));QVERIFY(bounds(button).bottom()<bounds(view).top());}
        const int pathHeight=path->height();
        window.resize(960,680);window.findChild<QSlider*>("thumbnailSize")->setValue(320);QTest::qWait(150);
        QCOMPARE(path->height(),pathHeight);QCOMPARE(path->toolTip(),entryDisplayPath(entry));QVERIFY(!view->horizontalScrollBar()->isVisible());QVERIFY(view->gridSize().width()<=view->viewport()->width());
        for(auto *button:window.centralWidget()->findChildren<QAbstractButton*>())if(button->isVisible())QVERIFY2(window.rect().contains(bounds(button)),qPrintable(button->objectName()));
        view->selectionModel()->clearSelection();for(auto *button:batch){QVERIFY(button->isVisible());QVERIFY(!button->isEnabled());}
        QVERIFY(QFile::exists(entry.path));
    }
    void repeatedMinimumResizeSettles_data() {
        QTest::addColumn<bool>("dark");QTest::newRow("light")<<false;QTest::newRow("dark")<<true;
    }
    void repeatedMinimumResizeSettles() {
        QFETCH(bool,dark);setTestScheme(dark?Qt::ColorScheme::Dark:Qt::ColorScheme::Light);QCOMPARE(ui::isDarkTheme(),dark);
        QTemporaryDir tmp;Catalog catalog(tmp.filePath("data"));QVERIFY(catalog.open());DecodeService decoder(tmp.filePath("cache"));
        const auto root=tmp.filePath("library");QVERIFY(QDir().mkpath(root));catalog.addRoot(root);
        auto entry=add(catalog,decoder,root+"/long-material-name-很长的素材名称-for-resize-regression.hdr",4096);
        catalog.setStatus(entry.path,"error",QString("长错误信息 with wrapping / ").repeated(50));
        GalleryWindow window(catalog,decoder);window.setReadingPaused(true);window.show();
        auto *view=window.findChild<QListView*>("galleryView");view->selectAll();
        auto *details=window.findChild<QTextEdit*>("detailsPanel");QVERIFY(details);
        class LayoutCounter final:public QObject {
        public:int events=0;
        bool eventFilter(QObject *,QEvent *event)override {if(event->type()==QEvent::Resize||event->type()==QEvent::LayoutRequest)++events;return false;}
        } counter;
        for(auto *widget:window.findChildren<QWidget*>())widget->installEventFilter(&counter);
        QElapsedTimer elapsed;elapsed.start();int heartbeat=0;QTimer timer;timer.setInterval(10);connect(&timer,&QTimer::timeout,&window,[&]{++heartbeat;});timer.start();
        auto *slider=window.findChild<QSlider*>("thumbnailSize");
        for(int i=0;i<100;++i) {
            window.resize(i%2?QSize(1672,940):window.minimumSize());
            if(i%20==0)slider->setValue(i%40?slider->minimum():slider->maximum());
            if(i%25==0)window.findChild<QToolButton*>(i%50?"listModeButton":"gridModeButton")->click();
            QTest::qWait(12);
        }
        QTest::qWait(200);const int settled=counter.events;QTest::qWait(150);
        QVERIFY2(counter.events-settled<40,"Layout keeps invalidating itself after the resize stops");
        QVERIFY(heartbeat>20);QVERIFY(elapsed.elapsed()<20000);QVERIFY(details->toPlainText().contains("长错误信息"));
        QVERIFY(!view->horizontalScrollBar()->isVisible());
        auto *inspector=window.findChild<QWidget*>("assetInspector");auto *scroll=inspector->findChild<QScrollArea*>();QVERIFY(scroll);QVERIFY(scroll->verticalScrollBar()->maximum()>0);
        scroll->verticalScrollBar()->setValue(scroll->verticalScrollBar()->maximum());QTest::qWait(50);
        QVERIFY(details->mapTo(scroll->viewport(),QPoint(0,details->height())).y()<=scroll->viewport()->height());
        setTestScheme(Qt::ColorScheme::Unknown);
    }
    void searchAndPauseStatesStayAligned() {
        QTemporaryDir tmp;Catalog catalog(tmp.filePath("data"));QVERIFY(catalog.open());DecodeService decoder(tmp.filePath("cache"));
        GalleryWindow window(catalog,decoder);window.show();
        auto *search=window.findChild<QLineEdit*>("searchEdit");auto *bar=window.findChild<QWidget*>("topBar");
        auto *pause=window.findChild<QPushButton*>("pauseReadingButton");QVERIFY(search&&bar&&pause);
        for(const auto scheme:{Qt::ColorScheme::Light,Qt::ColorScheme::Dark}) {
            setTestScheme(scheme);QCOMPARE(ui::isDarkTheme(),scheme==Qt::ColorScheme::Dark);
            for(const auto width:{960,1280,1672}){
                window.resize(width,940);QTest::qWait(60);
                const auto searchCenter=search->mapTo(bar,search->rect().center());
                QVERIFY(qAbs(searchCenter.y()-bar->rect().center().y())<=1);
                QVERIFY(search->actions().isEmpty()); // Magnifier is painted, unaffected by toolbutton padding.
                auto *brand=window.findChild<QWidget*>("brandHeader");auto *mark=window.findChild<QLabel*>("brandMark");auto *title=window.findChild<QLabel*>("appTitle");
                QVERIFY(brand&&mark&&title);
                const QRect markRect(mark->mapTo(brand,QPoint()),mark->size()),titleRect(title->mapTo(brand,QPoint()),title->size());
                QCOMPARE(titleRect.left()-markRect.right()-1,20);
                QCOMPARE(markRect.left(),12);
            }
            window.setReadingPaused(false);QTest::qWait(30);const auto running=pause->grab().toImage();QVERIFY(!pause->isChecked());QCOMPARE(pause->text(),QString("暂停读取"));
            window.setReadingPaused(true);QTest::qWait(30);const auto paused=pause->grab().toImage();QVERIFY(pause->isChecked());QCOMPARE(pause->text(),QString("继续读取"));
            QVERIFY(running.pixelColor(qRound(8*running.devicePixelRatio()),qRound(8*running.devicePixelRatio()))!=paused.pixelColor(qRound(8*paused.devicePixelRatio()),qRound(8*paused.devicePixelRatio())));
        }
        setTestScheme(Qt::ColorScheme::Unknown);
    }
    void summaryRowRewrapsWhenCountGrowsWithoutResize() {
        auto *summary=new QLabel("0 项");auto *actions=new QWidget;auto *flow=new FlowLayout(actions);
        flow->addWidget(new QPushButton("收藏所选",actions));flow->addWidget(new QPushButton("刷新所选",actions));
        const QString largerCount="已选择 100000 项，共 100000 项";
        QLabel measurement(largerCount);
        SummaryRow row(summary,actions);
        const int fixedWidth=qMax(measurement.sizeHint().width()+8,summary->sizeHint().width()+actions->sizeHint().width()+32);
        row.setFixedSize(fixedWidth,120);row.show();
        QTRY_VERIFY(qAbs(summary->geometry().center().y()-actions->geometry().center().y())<=4);
        summary->setText(largerCount);
        QTRY_VERIFY(actions->geometry().top()>summary->geometry().bottom());
        QCOMPARE(row.width(),fixedWidth);
        QVERIFY(row.rect().contains(actions->geometry()));
    }
    void combinedFiltersAndNumericSorting() {
        QTemporaryDir tmp; DecodeService decoder(tmp.filePath("cache"));GalleryModel model(decoder);GalleryFilter proxy;
        Entries entries;
        Entry a;a.path="/library/studio.hdr";a.format="hdr";a.width=4096;a.height=2048;a.size=100;a.modified=30;a.favorite=true;a.status="ready";
        Entry b=a;b.path="/library/sunset.exr";b.format="exr";b.width=8192;b.size=900;b.modified=10;b.favorite=false;
        Entry c=a;c.path="/library-other/forest.hdr";c.width=2048;c.size=20;c.modified=20;c.status="offline";
        entries<<a<<b<<c;model.setEntries(entries);proxy.setSourceModel(&model);
        proxy.setFilters("","hdr","/library",2,true,1);QCOMPARE(proxy.rowCount(),1);QCOMPARE(proxy.index(0,0).data().toString(),"studio.hdr");
        proxy.setFilters("","","",0,false,4);QCOMPARE(proxy.rowCount(),1);QCOMPARE(proxy.index(0,0).data().toString(),"forest.hdr");
        proxy.setFilters("","","",0,false,0);
        proxy.setSort(GalleryFilter::Size,Qt::DescendingOrder);QCOMPARE(proxy.index(0,0).data().toString(),"sunset.exr");
        proxy.setSort(GalleryFilter::Modified,Qt::AscendingOrder);QCOMPARE(proxy.index(0,0).data().toString(),"sunset.exr");
        proxy.setSort(GalleryFilter::Resolution,Qt::AscendingOrder);QCOMPARE(proxy.index(0,0).data().toString(),"forest.hdr");
        entries[2].status="ready";entries[2].width=16384;model.setEntries(entries);
        proxy.setFilters("","","",4,false,1);QCOMPARE(proxy.rowCount(),1);
    }
    void displayCaseChangesWithoutIdentityChange() {
        QTemporaryDir tmp;DecodeService decoder(tmp.filePath("cache"));GalleryModel model(decoder);
        Entry e;e.path="/library/mixed.exr";e.displayPath="/Library/Mixed.EXR";model.setEntries({e});
        QCOMPARE(model.index(0,0).data().toString(),QString("Mixed.EXR"));
        e.displayPath="/Library/MIXED.exr";model.setEntries({e});
        QCOMPARE(model.index(0,0).data().toString(),QString("MIXED.exr"));
        QVERIFY(model.index(0,0).data(Qt::ToolTipRole).toString().startsWith(e.displayPath));
    }
    void recentOrderingAndUnavailableThumbnails() {
        QTemporaryDir tmp; DecodeService decoder(tmp.filePath("cache"));GalleryModel model(decoder);GalleryFilter proxy;
        Entry a;a.path="/library/a.hdr";a.version="1";a.status="ready";
        Entry b=a;b.path="/library/b.hdr";b.status="missing";
        QImage cached(64,32,QImage::Format_RGB32);cached.fill(Qt::red);QVERIFY(cached.save(decoder.thumbnailPath(b)));
        model.setEntries({a,b});proxy.setSourceModel(&model);proxy.setRecent({b.path,a.path},true);
        QCOMPARE(proxy.index(0,0).data().toString(),"b.hdr");QVERIFY(!model.index(1,0).data(Qt::DecorationRole).isValid());
        proxy.setRecent({a.path},true);QCOMPARE(proxy.rowCount(),1);
    }
    void favoritesToRecentClearsFavoriteFilter() {
        QTemporaryDir tmp;Catalog catalog(tmp.filePath("data"));QVERIFY(catalog.open());
        DecodeService decoder(tmp.filePath("cache"));
        const auto favorite=add(catalog,decoder,tmp.filePath("favorite.hdr"),2048,true);
        const auto recentEntry=add(catalog,decoder,tmp.filePath("recent.exr"),4096);
        catalog.recordPreview(recentEntry.path);
        GalleryWindow window(catalog,decoder);window.setReadingPaused(true);window.show();
        auto *favorites=window.findChild<QPushButton*>("favoritesNavButton");
        auto *recent=window.findChild<QPushButton*>("recentButton");
        auto *onlyFavorites=window.findChild<QCheckBox*>("favoriteFilter");
        auto *view=window.findChild<QListView*>("galleryView");
        QVERIFY(favorites&&recent&&onlyFavorites&&view);
        for(int round=0;round<2;++round) {
            favorites->click();QVERIFY(onlyFavorites->isChecked());
            QCOMPARE(view->model()->rowCount(),1);
            QCOMPARE(view->model()->index(0,0).data().toString(),QString("favorite.hdr"));
            recent->click();QCOMPARE(view->model()->rowCount(),1);
            QCOMPARE(view->model()->index(0,0).data().toString(),QString("recent.exr"));
            QVERIFY(!onlyFavorites->isChecked());QVERIFY(!favorites->isChecked());QVERIFY(recent->isChecked());
        }
        onlyFavorites->setChecked(true);QCOMPARE(view->model()->rowCount(),0);
        onlyFavorites->setChecked(false);QCOMPARE(view->model()->rowCount(),1);
        QCOMPARE(catalog.recentPaths(),QStringList{recentEntry.path});
        const auto entries=catalog.entries();
        QVERIFY(std::any_of(entries.begin(),entries.end(),[&](const Entry &entry){return entry.path==favorite.path&&entry.favorite;}));
        QVERIFY(QFileInfo::exists(favorite.path));QVERIFY(QFileInfo::exists(recentEntry.path));
    }
    void clearRecentOnlyWhenSelectedAndPersists() {
        QTemporaryDir tmp;QVERIFY(tmp.isValid());const auto data=tmp.filePath("data");
        Catalog catalog(data);QVERIFY(catalog.open());DecodeService decoder(tmp.filePath("cache"));
        const auto first=add(catalog,decoder,tmp.filePath("first.hdr"),2048,true);
        const auto second=add(catalog,decoder,tmp.filePath("second.exr"),4096);
        catalog.recordPreview(first.path);catalog.recordPreview(second.path);
        GalleryWindow window(catalog,decoder);window.setReadingPaused(true);window.show();
        auto *recent=window.findChild<QPushButton*>("recentButton");auto *clear=window.findChild<QPushButton*>("clearRecentButton");
        auto *all=window.findChild<QPushButton*>("allMaterialsButton");auto *view=window.findChild<QListView*>("galleryView");
        QVERIFY(recent&&clear&&all&&view);QVERIFY(!clear->isVisible());
        recent->click();QVERIFY(clear->isVisible());QVERIFY(clear->isEnabled());QCOMPARE(view->model()->rowCount(),2);
        if(!qEnvironmentVariableIsEmpty("HDRSHELF_RECENT_SCREENSHOT")){QTest::qWait(100);QVERIFY(window.grab().save(qEnvironmentVariable("HDRSHELF_RECENT_SCREENSHOT")));}
        all->click();QVERIFY(!clear->isVisible());QCOMPARE(catalog.recentPaths().size(),2);
        recent->click();clear->click();QVERIFY(recent->isChecked());QVERIFY(clear->isVisible());QVERIFY(!clear->isEnabled());
        QCOMPARE(view->model()->rowCount(),0);QVERIFY(catalog.recentPaths().isEmpty());
        QCOMPARE(catalog.entries().size(),2);const auto retained=catalog.entries();QVERIFY(std::any_of(retained.begin(),retained.end(),[&](const Entry &entry){return entry.path==first.path&&entry.favorite;}));
        QVERIFY(QFileInfo::exists(first.path));QVERIFY(QFileInfo::exists(second.path));
        Catalog reopened(data);QVERIFY(reopened.open());QVERIFY(reopened.recentPaths().isEmpty());QCOMPARE(reopened.entries().size(),2);
        all->click();QVERIFY(!clear->isVisible());QCOMPARE(view->model()->rowCount(),2);
        catalog.recordPreview(first.path);recent->click();QVERIFY(clear->isEnabled());QCOMPARE(view->model()->rowCount(),1);
        auto *menu=window.findChild<QMenu*>("fileContextMenu");QVERIFY(menu);QVERIFY(!window.findChild<QAction*>("removeMissingAction"));
        auto *trash=window.findChild<QAction*>("trashFilesAction");QVERIFY(trash);QCOMPARE(trash->text(),QString("删除文件"));QVERIFY(menu->actions().contains(trash));
        for(const auto *action:menu->actions())QVERIFY(!action->text().contains("从图库移除"));
        auto *banner=window.findChild<QPushButton*>("missingBanner");QVERIFY(banner);QVERIFY(!banner->text().contains("从图库移除"));
    }
    void subdirectoriesRecentAndMissingBanner() {
        QTemporaryDir tmp;Catalog catalog(tmp.filePath("data"));QVERIFY(catalog.open());
        const auto root=tmp.filePath("library"),child=root+"/outdoor/sunset";QVERIFY(QDir().mkpath(child));catalog.addRoot(root);
        DecodeService decoder(tmp.filePath("cache"));auto a=add(catalog,decoder,root+"/a.hdr",4096);auto b=add(catalog,decoder,child+"/b.exr",8192);
        catalog.recordPreview(b.path);catalog.setStatus(b.path,"missing","fixture missing");
        GalleryWindow window(catalog,decoder);window.show();
        auto *tree=window.findChild<QTreeWidget*>("directoryTree");auto *all=window.findChild<QPushButton*>("allMaterialsButton");
        auto *recent=window.findChild<QPushButton*>("recentButton");auto *banner=window.findChild<QPushButton*>("missingBanner");auto *view=window.findChild<QListView*>("galleryView");
        QVERIFY(tree&&all&&recent&&banner&&view);QTreeWidgetItem *childItem=nullptr;QTreeWidgetItemIterator it(tree);while(*it){if((*it)->data(0,Qt::UserRole).toString()==normalizedPath(child))childItem=*it;++it;}QVERIFY(childItem);
        tree->setCurrentItem(childItem);QCOMPARE(view->model()->rowCount(),1);QVERIFY(!all->isChecked());
        recent->click();QCOMPARE(view->model()->rowCount(),1);QCOMPARE(view->model()->index(0,0).data().toString(),"b.exr");QVERIFY(banner->isVisible());
        window.findChild<QLineEdit*>("searchEdit")->setText("no-match");window.findChild<QComboBox*>("formatFilter")->setCurrentIndex(1);window.findChild<QCheckBox*>("favoriteFilter")->setChecked(true);
        all->click();QCOMPARE(view->model()->rowCount(),2);QVERIFY(all->isChecked());QVERIFY(!recent->isChecked());QVERIFY(!tree->currentItem());
        for(const char *name:{"rootFilter","statusFilter","concurrencyCombo","backgroundDecode","automaticScan","cancelScanButton","fileActionsButton"})QVERIFY(!window.findChild<QObject*>(name));
        QVERIFY(!window.findChild<QPushButton*>("cancelFileOperationButton")->isVisible());QCOMPARE(window.findChild<QPushButton*>("duplicatesButton")->text(),QString("文件查重"));
    }
    void missingBannerClearsFiltersAndNavigation() {
        QTemporaryDir tmp;Catalog catalog(tmp.filePath("data"));QVERIFY(catalog.open());const auto root=tmp.filePath("library"),child=root+"/Child";QVERIFY(QDir().mkpath(child));catalog.addRoot(root);DecodeService decoder(tmp.filePath("cache"));
        auto ready=add(catalog,decoder,root+"/ready.hdr",4096),missing=add(catalog,decoder,child+"/missing.exr",8192),offline=add(catalog,decoder,root+"/offline.hdr",2048);catalog.setStatus(missing.path,"missing","fixture");catalog.setStatus(offline.path,"offline","fixture");catalog.recordPreview(ready.path);
        GalleryWindow window(catalog,decoder);window.setReadingPaused(true);window.show();auto *view=window.findChild<QListView*>("galleryView");auto *tree=window.findChild<QTreeWidget*>("directoryTree");auto *banner=window.findChild<QPushButton*>("missingBanner");auto *all=window.findChild<QPushButton*>("allMaterialsButton");auto *recent=window.findChild<QPushButton*>("recentButton");QVERIFY(banner&&all&&recent);
        QTreeWidgetItem *childItem=nullptr;QTreeWidgetItemIterator it(tree);while(*it){if((*it)->data(0,Qt::UserRole).toString()==normalizedPath(child))childItem=*it;++it;}QVERIFY(childItem);tree->setCurrentItem(childItem);
        auto *search=window.findChild<QLineEdit*>("searchEdit");auto *format=window.findChild<QComboBox*>("formatFilter");auto *resolution=window.findChild<QComboBox*>("resolutionFilter");auto *favorite=window.findChild<QCheckBox*>("favoriteFilter");search->setText("nothing");format->setCurrentIndex(1);resolution->setCurrentIndex(4);favorite->setChecked(true);
        banner->click();QCOMPARE(view->model()->rowCount(),2);QVERIFY(banner->isChecked());QVERIFY(!all->isChecked());QVERIFY(!tree->currentItem());QVERIFY(search->text().isEmpty());QCOMPARE(format->currentIndex(),0);QCOMPARE(resolution->currentIndex(),0);QVERIFY(!favorite->isChecked());
        recent->click();QCOMPARE(view->model()->rowCount(),1);QCOMPARE(view->model()->index(0,0).data().toString(),QString("ready.hdr"));QVERIFY(!banner->isChecked());banner->click();QVERIFY(!recent->isChecked());QCOMPARE(view->model()->rowCount(),2);
        all->click();QCOMPARE(view->model()->rowCount(),3);QVERIFY(!banner->isChecked());banner->click();tree->setCurrentItem(childItem);QCOMPARE(view->model()->rowCount(),1);QVERIFY(!banner->isChecked());
        banner->click();QVERIFY(catalog.removeFiles({missing.path,offline.path}));QTRY_COMPARE(view->model()->rowCount(),0);QVERIFY(banner->isVisible());QVERIFY(banner->isChecked());all->click();QCOMPARE(view->model()->rowCount(),1);
        auto *sort=window.findChild<QComboBox*>("sortCombo");QVERIFY(sort);
        QCOMPARE(format->accessibleName(),QString("筛选格式"));QCOMPARE(resolution->accessibleName(),QString("筛选分辨率"));QCOMPARE(sort->accessibleName(),QString("排序方式"));
        for(auto *field:{format,resolution,sort})QVERIFY(field->isVisible());
        for(const auto *name:{"sortAscendingButton","sortDescendingButton"}){auto *direction=window.findChild<QToolButton*>(name);QVERIFY(direction);QVERIFY(direction->isVisible());QVERIFY(!direction->accessibleName().isEmpty());}
        QVERIFY(!window.findChild<QComboBox*>("statusFilter"));
    }
    void contextMenuTargetsClickedItemAndPreservesMultiSelection() {
        QTemporaryDir tmp;Catalog catalog(tmp.filePath("data"));QVERIFY(catalog.open());DecodeService decoder(tmp.filePath("cache"));add(catalog,decoder,tmp.filePath("a.hdr"),4);add(catalog,decoder,tmp.filePath("b.hdr"),4);add(catalog,decoder,tmp.filePath("c.hdr"),4);
        GalleryWindow window(catalog,decoder);window.setReadingPaused(true);window.show();auto *view=window.findChild<QListView*>("galleryView");QTRY_VERIFY(view->visualRect(view->model()->index(2,0)).isValid());auto *menu=window.findChild<QMenu*>("fileContextMenu");QVERIFY(menu);
        auto first=view->model()->index(0,0),second=view->model()->index(1,0),third=view->model()->index(2,0);view->selectionModel()->select(first,QItemSelectionModel::ClearAndSelect);
        auto invoke=[&](const QModelIndex &index){QTimer::singleShot(0,menu,&QMenu::close);return QMetaObject::invokeMethod(view,"customContextMenuRequested",Qt::DirectConnection,Q_ARG(QPoint,view->visualRect(index).center()));};
        QVERIFY(invoke(second));QCOMPARE(view->selectionModel()->selectedIndexes(),QModelIndexList{second});view->selectionModel()->select(third,QItemSelectionModel::Select);QVERIFY(invoke(second));QCOMPARE(view->selectionModel()->selectedIndexes().size(),2);QVERIFY(view->selectionModel()->isSelected(second));QVERIFY(view->selectionModel()->isSelected(third));
    }
    void sharedAssetsSettingsBrowsingAndCopyRefresh() {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        const auto clearSetting = qScopeGuard([] { QSettings().remove("gallery/sharedAssetsDirectory"); });
        const auto shared = tmp.filePath("shared"), library = tmp.filePath("library");
        QVERIFY(QDir().mkpath(shared + "/subfolder"));
        QVERIFY(QDir().mkpath(library));
        const auto path = shared + "/subfolder/Studio.hdr";
        auto output = OIIO::ImageOutput::create(path.toStdString());
        QVERIFY(output);
        const OIIO::ImageSpec spec(4, 2, 3, OIIO::TypeDesc::FLOAT);
        const QVector<float> pixels{
            .2f,.35f,.9f, .25f,.5f,1.1f, 1.6f,1.1f,.4f, 4.0f,2.9f,1.9f,
            .1f,.3f,.6f, .2f,.55f,.7f, 1.0f,.7f,.3f, 1.5f,.8f,.25f
        };
        QVERIFY(output->open(path.toStdString(), spec));
        QVERIFY(output->write_image(OIIO::TypeDesc::FLOAT, pixels.constData()));
        QVERIFY(output->close());
        for (const auto &name : {"old.exr", "skip.jpg", ".hdrshelf-copy-fixture.part"}) {
            QFile file(QDir(shared).filePath(name));
            QVERIFY(file.open(QIODevice::WriteOnly));
            QVERIFY(file.write("fixture") > 0);
        }
        Catalog catalog(tmp.filePath("data"));
        QVERIFY(catalog.open());
        catalog.addRoot(library);
        DecodeService decoder(tmp.filePath("cache"));
        const auto sourcePath = library + "/Local.HDR";
        QVERIFY(QFile::copy(path, sourcePath));
        Entry source;
        source.path = normalizedPath(sourcePath);
        source.displayPath = displayPathForFile(sourcePath);
        source.version = fileVersion(source.path);
        source.size = QFileInfo(sourcePath).size();
        source.format = "hdr";
        catalog.upsert({source});
        GalleryWindow window(catalog, decoder);
        window.setReadingPaused(true);
        window.show();
        auto *publicPage = window.findChild<QPushButton *>("sharedAssetsButton");
        auto *duplicate = window.findChild<QPushButton *>("duplicatesButton");
        auto *localPage = window.findChild<QPushButton *>("allMaterialsButton");
        auto *view = window.findChild<QListView *>("galleryView");
        auto *empty = window.findChild<QLabel *>("galleryEmptyState");
        auto *refresh = window.findChild<QPushButton *>("refreshButton");
        auto *shareAction = window.findChild<QAction *>("addToSharedAssetsAction");
        QVERIFY(publicPage && duplicate && localPage && view && empty && refresh && shareAction);
        QCOMPARE(publicPage->text(), QString("公用素材"));
        QTRY_VERIFY(publicPage->geometry().bottom() < duplicate->geometry().top());
        publicPage->click();
        QVERIFY(publicPage->isChecked() && !localPage->isChecked());
        QVERIFY(empty->text().contains("在设置中"));

        auto *settings = window.findChild<QPushButton *>("cacheSettingsButton");
        QVERIFY(settings);
        bool saved = false;
        QTimer::singleShot(0, &window, [&] {
            auto *dialog = window.findChild<QDialog *>("cacheSettingsDialog");
            if (!dialog) return;
            auto *edit = dialog->findChild<QLineEdit *>("sharedAssetsPathEdit");
            auto *apply = dialog->findChild<QPushButton *>("saveSharedAssetsPathButton");
            if (edit && apply) {
                edit->setText(QDir::toNativeSeparators(shared));
                apply->click();
                saved = !apply->isEnabled() && window.sharedAssetsDirectory() == shared;
                const auto capture = qEnvironmentVariable("HDRSHELF_UI_CAPTURE");
                if (!capture.isEmpty()) dialog->grab().save(capture + "/shared-settings.png");
            }
            dialog->reject();
        });
        settings->click();
        QVERIFY(saved);
        QCOMPARE(QSettings().value("gallery/sharedAssetsDirectory").toString(), shared);
        QTRY_COMPARE(view->model()->rowCount(), 2);
        QVERIFY(!shareAction->isVisible());
        QCOMPARE(view->model()->index(1, 0).data().toString(), QString("Studio.hdr"));
        QVERIFY(QMetaObject::invokeMethod(view, "doubleClicked", Qt::DirectConnection, Q_ARG(QModelIndex, view->model()->index(1, 0))));
        auto *preview = window.findChild<PreviewDialog *>();
        QVERIFY(preview);
        QTRY_COMPARE_WITH_TIMEOUT(preview->displayedRegion().size(), QSize(4, 2), 10000);
        preview->close();

        QVERIFY(QFile::remove(shared + "/old.exr"));
        refresh->click();
        QTRY_COMPARE(view->model()->rowCount(), 1);
        localPage->click();
        QCOMPARE(view->model()->rowCount(), 1);
        QTRY_VERIFY(view->visualRect(view->model()->index(0, 0)).isValid());
        auto *menu = window.findChild<QMenu *>("fileContextMenu");
        QVERIFY(menu && shareAction->isVisible());
        QTimer::singleShot(0, menu, [&] {
            // Select the right-click action, then enter the shared page while the
            // copy is still active so only copy completion can trigger the scan.
            menu->close();
            shareAction->trigger();
            publicPage->click();
        });
        const auto point = view->visualRect(view->model()->index(0, 0)).center();
        QVERIFY(QMetaObject::invokeMethod(view, "customContextMenuRequested", Qt::DirectConnection, Q_ARG(QPoint, point)));
        QVERIFY(publicPage->isChecked());
        QTRY_COMPARE_WITH_TIMEOUT(view->model()->rowCount(), 2, 10000);
        QVERIFY(!window.fileOperationsBusy());
        QFile copy(shared + "/Local.HDR");
        QFile original(source.path);
        QVERIFY(copy.open(QIODevice::ReadOnly));
        QVERIFY(original.open(QIODevice::ReadOnly));
        QCOMPARE(copy.readAll(), original.readAll());
        copy.close();
        QCOMPARE(fileVersion(source.path), source.version);
        QCOMPARE(catalog.entries().size(), 1);
        QCOMPARE(catalog.roots(), QStringList{normalizedPath(library)});
        window.setReadingPaused(false);
        QTRY_VERIFY_WITH_TIMEOUT(!view->model()->index(0, 0).data(Qt::DecorationRole).value<QPixmap>().isNull(), 10000);
        QTRY_VERIFY_WITH_TIMEOUT(!view->model()->index(1, 0).data(Qt::DecorationRole).value<QPixmap>().isNull(), 10000);
        const auto capture = qEnvironmentVariable("HDRSHELF_UI_CAPTURE");
        if (!capture.isEmpty()) QVERIFY(window.grab().save(capture + "/shared-gallery.png"));
    }
    void sharedAssetsPathChangeInvalidatesOlderScan() {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        const auto clearSetting = qScopeGuard([] { QSettings().remove("gallery/sharedAssetsDirectory"); });
        const auto first = tmp.filePath("first"), second = tmp.filePath("second");
        for (const auto &path : {first, second}) {
            QVERIFY(QDir().mkpath(path));
            QFile file(QDir(path).filePath(QFileInfo(path).fileName() + ".hdr"));
            QVERIFY(file.open(QIODevice::WriteOnly));
            QVERIFY(file.write("fixture") > 0);
        }
        Catalog catalog(tmp.filePath("data"));
        QVERIFY(catalog.open());
        DecodeService decoder(tmp.filePath("cache"));
        GalleryWindow window(catalog, decoder);
        window.setReadingPaused(true);
        window.findChild<QPushButton *>("sharedAssetsButton")->click();
        QVERIFY(window.setSharedAssetsDirectory(first).isEmpty());
        QVERIFY(window.setSharedAssetsDirectory(second).isEmpty());
        QVERIFY(!window.setSharedAssetsDirectory("relative/path").isEmpty());
        QCOMPARE(window.sharedAssetsDirectory(), second);
        auto *view = window.findChild<QListView *>("galleryView");
        QTRY_COMPARE(view->model()->rowCount(), 1);
        QCOMPARE(view->model()->index(0, 0).data().toString(), QString("second.hdr"));
        QVERIFY(window.setSharedAssetsDirectory(tmp.filePath("offline")).isEmpty());
        QTRY_VERIFY(window.findChild<QLabel *>("galleryEmptyState")->text().contains("无法读取"));
        QCOMPARE(view->model()->rowCount(), 0);
        QVERIFY(window.setSharedAssetsDirectory({}).isEmpty());
        QVERIFY(window.findChild<QLabel *>("galleryEmptyState")->text().contains("在设置中"));
    }
    void sharedThumbnailMetadataSurvivesRestart() {
        QTemporaryDir tmp;QVERIFY(tmp.isValid());
        const auto root=tmp.filePath("shared");QVERIFY(QDir().mkpath(root));
        const auto a=root+"/a.hdr",b=root+"/b.hdr";
        QVERIFY(solidHdr(a,4,true));QVERIFY(solidHdr(b,6,false));
        const auto reset=qScopeGuard([]{QSettings().remove("gallery/sharedAssetsDirectory");});
        QSettings().setValue("gallery/sharedAssetsDirectory",root);
        Catalog catalog(tmp.filePath("data"));QVERIFY(catalog.open());
        DecodeService decoder(tmp.filePath("cache"));
        const auto openShared=[&](GalleryWindow &window){window.show();window.findChild<QPushButton*>("sharedAssetsButton")->click();};
        const auto warmed=[&](const QString &path,int width){
            Entry entry;entry.path=normalizedPath(path);entry.version=fileVersion(entry.path);
            return readCachedThumbnailMetadata(decoder.cacheDirectory(),entry)&&entry.width==width&&entry.height==2&&entry.channels==3&&!entry.color.isEmpty();
        };
        {
            GalleryWindow window(catalog,decoder);openShared(window);
            QTRY_VERIFY_WITH_TIMEOUT(warmed(a,4)&&warmed(b,6)&&window.readsIdle(),15000);
        }
        {
            GalleryWindow window(catalog,decoder);QSignalSpy launched(&decoder,&DecodeService::started);openShared(window);
            const auto *source=window.findChild<GalleryModel*>();QVERIFY(source);
            QTRY_COMPARE(source->rowCount(),2);
            for(const auto &e:source->entries()){QCOMPARE(e.status,"ready");QCOMPARE(e.width,e.path.endsWith("a.hdr")?4:6);}
            QTest::qWait(100);QCOMPARE(launched.size(),0);
        }
        Entry stale;stale.path=normalizedPath(b);stale.version=fileVersion(stale.path);
        QFile broken(decoder.thumbnailPath(stale));QVERIFY(broken.open(QIODevice::WriteOnly|QIODevice::Truncate));
        QCOMPARE(broken.write("bad PNG"),qint64(7));broken.close();
        {
            GalleryWindow window(catalog,decoder);QSignalSpy launched(&decoder,&DecodeService::started);openShared(window);
            QTRY_VERIFY_WITH_TIMEOUT(warmed(b,6)&&window.readsIdle(),15000);
            QVERIFY(warmed(a,4));QCOMPARE(launched.size(),1);
        }
    }
    void replacedPreviewRefreshesThumbnailAndReusesWindow_data() {
        QTest::addColumn<bool>("shared");
        QTest::newRow("local-index")<<false;
        QTest::newRow("shared-directory")<<true;
    }
    void replacedPreviewRefreshesThumbnailAndReusesWindow() {
        QFETCH(bool,shared);
        QTemporaryDir tmp;QVERIFY(tmp.isValid());
        const auto root=tmp.filePath("materials");QVERIFY(QDir().mkpath(root));
        const auto path=root+"/trial.hdr";QVERIFY(solidHdr(path,4,true));
        const auto reset=qScopeGuard([]{QSettings().remove("gallery/sharedAssetsDirectory");});
        Catalog catalog(tmp.filePath("data"));QVERIFY(catalog.open());
        if(shared)QSettings().setValue("gallery/sharedAssetsDirectory",root);
        else catalog.addRoot(root);
        DecodeService decoder(tmp.filePath("cache"));GalleryWindow window(catalog,decoder);window.show();
        window.findChild<QPushButton*>(shared?"sharedAssetsButton":"refreshButton")->click();
        auto *view=window.findChild<QListView*>("galleryView");auto *source=window.findChild<GalleryModel*>();
        QVERIFY(view&&source);
        const auto picture=[&]{return view->model()->index(0,0).data(Qt::DecorationRole).value<QPixmap>();};
        const auto open=[&]{return QMetaObject::invokeMethod(view,"doubleClicked",Qt::DirectConnection,Q_ARG(QModelIndex,view->model()->index(0,0)));};
        QTRY_VERIFY_WITH_TIMEOUT(!picture().isNull()&&window.readsIdle(),15000);
        QVERIFY(open());auto *preview=window.findChild<PreviewDialog*>();QVERIFY(preview);
        QTRY_COMPARE_WITH_TIMEOUT(preview->displayedRegion().size(),QSize(4,2),15000);
        preview->close();QVERIFY(!preview->isVisible());QVERIFY(preview->displayedRegion().isEmpty());
        const auto oldVersion=source->entry(0).version;QVERIFY(solidHdr(path,6,false));
        window.setReadingPaused(true);
        QSignalSpy changed(preview,&PreviewDialog::sourceInvalidated);
        QVERIFY(open());QTRY_COMPARE_WITH_TIMEOUT(changed.size(),1,15000);
        QCOMPARE(source->entry(0).version,fileVersion(path));QVERIFY(source->entry(0).version!=oldVersion);
        if(!shared)QCOMPARE(catalog.entries().front().version,source->entry(0).version);
        QVERIFY(picture().isNull());
        preview->close();window.setReadingPaused(false);
        QTRY_VERIFY_WITH_TIMEOUT(!picture().isNull()&&picture().toImage().pixelColor(0,0).green()>150,15000);
        QVERIFY(open());QCOMPARE(window.findChildren<PreviewDialog*>().size(),1);QVERIFY(preview->isVisible());
        QTRY_COMPARE_WITH_TIMEOUT(preview->displayedRegion().size(),QSize(6,2),15000);
        preview->close();QVERIFY(preview->displayedRegion().isEmpty());
    }
    void sharedPartialScanReportsUnreadableDirectory() {
#ifdef Q_OS_WIN
        QSKIP("This temporary permission fixture uses POSIX directory modes");
#else
        QTemporaryDir tmp;QVERIFY(tmp.isValid());
        const auto root=tmp.filePath("shared"),blocked=root+"/blocked";QVERIFY(QDir().mkpath(blocked));
        QVERIFY(solidHdr(root+"/good.hdr",4,true));QVERIFY(solidHdr(blocked+"/hidden.hdr",6,false));
        const auto original=QFileInfo(blocked).permissions();
        const auto restore=qScopeGuard([&]{QFile::setPermissions(blocked,original);QSettings().remove("gallery/sharedAssetsDirectory");});
        QVERIFY(QFile::setPermissions(blocked,{}));
        if(QFileInfo(blocked).isReadable())QSKIP("Directory permissions are bypassed by the current account");
        QSettings().setValue("gallery/sharedAssetsDirectory",root);
        Catalog catalog(tmp.filePath("data"));QVERIFY(catalog.open());DecodeService decoder(tmp.filePath("cache"));
        GalleryWindow window(catalog,decoder);window.setReadingPaused(true);window.show();
        window.findChild<QPushButton*>("sharedAssetsButton")->click();
        auto *view=window.findChild<QListView*>("galleryView");auto *status=window.findChild<QLabel*>("galleryTaskStatus");
        QVERIFY(view&&status);
        QTRY_COMPARE(view->model()->rowCount(),1);
        QVERIFY(status->text().contains("1 个目录未读取"));
        QVERIFY(QFile::setPermissions(blocked,original));window.findChild<QPushButton*>("refreshButton")->click();
        QTRY_COMPARE(view->model()->rowCount(),2);QVERIFY(!status->text().contains("未读取"));
#endif
    }
    void wheelSizingFavoriteMenuAndArrowSort() {
        QTemporaryDir tmp;Catalog catalog(tmp.filePath("data"));QVERIFY(catalog.open());DecodeService decoder(tmp.filePath("cache"));
        add(catalog,decoder,tmp.filePath("a.hdr"),4);add(catalog,decoder,tmp.filePath("b.hdr"),8);
        GalleryWindow window(catalog,decoder);window.setReadingPaused(true);window.show();auto *view=window.findChild<QListView*>("galleryView");auto *size=window.findChild<QSlider*>("thumbnailSize");
        size->setValue(208);auto wheel=[&](int delta,Qt::KeyboardModifiers keys){QWheelEvent e(QPointF(30,30),QPointF(view->viewport()->mapToGlobal(QPoint(30,30))),QPoint(),QPoint(0,delta),Qt::NoButton,keys,Qt::NoScrollPhase,false);QApplication::sendEvent(view->viewport(),&e);};
        wheel(120,Qt::ControlModifier);QCOMPARE(size->value(),224);QCOMPARE(view->gridSize().width(),224);wheel(-120,Qt::ControlModifier);QCOMPARE(size->value(),208);wheel(120,Qt::NoModifier);QCOMPARE(size->value(),208);size->setValue(320);wheel(120,Qt::ControlModifier);QCOMPARE(size->value(),320);size->setValue(128);wheel(-120,Qt::ControlModifier);QCOMPARE(size->value(),128);wheel(60,Qt::ControlModifier);QCOMPARE(size->value(),128);wheel(60,Qt::ControlModifier);QCOMPARE(size->value(),144);
        auto *ascending=window.findChild<QToolButton*>("sortAscendingButton"),*descending=window.findChild<QToolButton*>("sortDescendingButton");QVERIFY(ascending&&descending);descending->click();QCOMPARE(view->model()->index(0,0).data().toString(),QString("b.hdr"));QVERIFY(!ascending->isChecked());ascending->click();QCOMPARE(view->model()->index(0,0).data().toString(),QString("a.hdr"));
        window.findChild<QPushButton*>("recentButton")->click();QVERIFY(!ascending->isEnabled());QVERIFY(!descending->isEnabled());window.findChild<QPushButton*>("allMaterialsButton")->click();QVERIFY(ascending->isEnabled());QVERIFY(descending->isEnabled());
        view->selectAll();auto *favorite=window.findChild<QAction*>("favoriteAction"),*unfavorite=window.findChild<QAction*>("unfavoriteAction");QVERIFY(favorite&&unfavorite);favorite->trigger();for(const auto &e:catalog.entries())QVERIFY(e.favorite);unfavorite->trigger();for(const auto &e:catalog.entries())QVERIFY(!e.favorite);
    }
    void directoryRefreshOnlyScansChosenSubtree() {
        QTemporaryDir tmp;Catalog catalog(tmp.filePath("data"));QVERIFY(catalog.open());DecodeService decoder(tmp.filePath("cache"));const auto root=tmp.filePath("library"),child=root+"/child";QVERIFY(QDir().mkpath(child+"/excluded"));catalog.addRoot(root);
        auto outside=add(catalog,decoder,root+"/outside.hdr",4);auto before=add(catalog,decoder,child+"/before.hdr",4);catalog.setExclusions({child+"/excluded"});
        GalleryWindow window(catalog,decoder);window.setReadingPaused(true);window.show();QVERIFY(QFile::remove(outside.path));QVERIFY(QFile::remove(before.path));
        for(const auto &path:{child+"/new.hdr",root+"/unscanned.hdr",child+"/excluded/hidden.hdr"}){QFile f(path);QVERIFY(f.open(QIODevice::WriteOnly));f.write("fixture");}
        auto *tree=window.findChild<QTreeWidget*>("directoryTree");QTreeWidgetItem *item=nullptr;QTreeWidgetItemIterator it(tree);while(*it){if((*it)->data(0,Qt::UserRole).toString()==normalizedPath(child))item=*it;++it;}QVERIFY(item);tree->scrollToItem(item);
        QTimer pump;connect(&pump,&QTimer::timeout,&window,[&]{auto *menu=window.findChild<QMenu*>("directoryContextMenu");if(menu&&menu->isVisible()){auto *action=menu->findChild<QAction*>("refreshDirectoryAction");if(action){pump.stop();QTest::mouseClick(menu,Qt::LeftButton,Qt::NoModifier,menu->actionGeometry(action).center());}}});pump.start(10);
        QVERIFY(QMetaObject::invokeMethod(tree,"customContextMenuRequested",Qt::DirectConnection,Q_ARG(QPoint,tree->visualItemRect(item).center())));
        QTRY_COMPARE_WITH_TIMEOUT(catalog.entries().size(),3,10000);QTRY_VERIFY_WITH_TIMEOUT(window.findChild<QPushButton*>("refreshButton")->isEnabled(),10000);
        for(const auto &e:catalog.entries()){QVERIFY(!e.path.endsWith("unscanned.hdr"));QVERIFY(!e.path.endsWith("hidden.hdr"));if(e.path==outside.path)QCOMPARE(e.status,QString("ready"));if(e.path==before.path)QCOMPARE(e.status,QString("missing"));}
    }
    void explicitRefreshRetiresUnavailableDirectoriesAndCaches() {
        QTemporaryDir tmp;Catalog catalog(tmp.filePath("data"));QVERIFY(catalog.open());
        const auto root=tmp.filePath("library"),offline=tmp.filePath("offline"),child=root+"/missing-child";
        QVERIFY(QDir().mkpath(child));QVERIFY(QDir().mkpath(offline));catalog.addRoot(root);catalog.addRoot(offline);
        const auto cacheRoot=tmp.filePath("HDRShelf-cache-v1");QVERIFY(CacheStore::prepare(cacheRoot));
        DecodeService decoder(CacheStore::thumbnails(cacheRoot));
        const auto good=add(catalog,decoder,root+"/good.hdr",4);
        const auto missing=add(catalog,decoder,child+"/missing.hdr",4,true);
        const auto unavailable=add(catalog,decoder,offline+"/offline.hdr",4,true);
        catalog.recordPreview(missing.path);catalog.recordPreview(unavailable.path);
        const auto recent=catalog.recentPaths(),roots=catalog.roots();
        for(const auto &e:{good,missing,unavailable})QVERIFY(QFileInfo::exists(decoder.thumbnailPath(e)));
        // Moving temporary folders simulates unavailable media without deleting source data.
        QVERIFY(QDir().rename(child,tmp.filePath("moved-child")));QVERIFY(QDir().rename(offline,offline+"-moved"));
        GalleryWindow window(catalog,decoder);window.setReadingPaused(true);window.show();
        auto *refresh=window.findChild<QPushButton*>("refreshButton");QVERIFY(refresh);refresh->click();
        QTRY_COMPARE_WITH_TIMEOUT(catalog.entries().size(),1,10000);QTRY_VERIFY(refresh->isEnabled());
        QCOMPARE(catalog.entries().front().path,good.path);QCOMPARE(catalog.roots(),roots);QCOMPARE(catalog.recentPaths(),recent);
        QVERIFY(QFileInfo::exists(decoder.thumbnailPath(good)));
        QVERIFY(!QFileInfo::exists(decoder.thumbnailPath(missing)));QVERIFY(!QFileInfo::exists(decoder.thumbnailPath(unavailable)));
        QVERIFY(QFileInfo::exists(tmp.filePath("moved-child/missing.hdr")));QVERIFY(QFileInfo::exists(offline+"-moved/offline.hdr"));
        QTRY_COMPARE(window.findChild<QListView*>("galleryView")->model()->rowCount(),1);
        // Independent favorites survive index retirement and apply when media returns.
        catalog.upsert({missing,unavailable});const auto restored=catalog.entries();
        for(const auto &e:restored)if(e.path==missing.path||e.path==unavailable.path)QVERIFY(e.favorite);
    }
    void chosenDirectoryRefreshRetiresOnlyItsNonExcludedSubtree() {
        QTemporaryDir tmp;Catalog catalog(tmp.filePath("data"));QVERIFY(catalog.open());
        const auto root=tmp.filePath("library"),child=root+"/child",excluded=child+"/excluded",other=tmp.filePath("other");
        QVERIFY(QDir().mkpath(excluded));QVERIFY(QDir().mkpath(other));catalog.addRoot(root);catalog.addRoot(other);
        catalog.setExclusions({excluded});const auto exclusions=catalog.exclusions();
        const auto cacheRoot=tmp.filePath("HDRShelf-cache-v1");QVERIFY(CacheStore::prepare(cacheRoot));
        DecodeService decoder(CacheStore::thumbnails(cacheRoot));
        const auto selected=add(catalog,decoder,child+"/selected.hdr",4),outside=add(catalog,decoder,other+"/outside.hdr",4);
        // A historical row and cache under an exclusion must not be swept with its parent.
        const auto protectedEntry=add(catalog,decoder,excluded+"/protected.hdr",4);
        GalleryWindow window(catalog,decoder);window.setReadingPaused(true);window.show();
        auto *tree=window.findChild<QTreeWidget*>("directoryTree");QVERIFY(tree);QTreeWidgetItem *item=nullptr;
        QTreeWidgetItemIterator it(tree);while(*it){if((*it)->data(0,Qt::UserRole).toString()==normalizedPath(child))item=*it;++it;}QVERIFY(item);tree->scrollToItem(item);
        QVERIFY(QDir().rename(child,child+"-moved"));QVERIFY(QDir().rename(other,other+"-moved"));
        QTimer pump;connect(&pump,&QTimer::timeout,&window,[&]{auto *menu=window.findChild<QMenu*>("directoryContextMenu");if(menu&&menu->isVisible()){auto *action=menu->findChild<QAction*>("refreshDirectoryAction");if(action){pump.stop();QTest::mouseClick(menu,Qt::LeftButton,Qt::NoModifier,menu->actionGeometry(action).center());}}});pump.start(10);
        QVERIFY(QMetaObject::invokeMethod(tree,"customContextMenuRequested",Qt::DirectConnection,Q_ARG(QPoint,tree->visualItemRect(item).center())));
        QTRY_COMPARE_WITH_TIMEOUT(catalog.entries().size(),2,10000);QTRY_VERIFY(window.findChild<QPushButton*>("refreshButton")->isEnabled());
        const auto retained=catalog.entries();for(const auto &e:retained){QVERIFY(e.path!=selected.path);QCOMPARE(e.status,QString("ready"));}
        QVERIFY(!QFileInfo::exists(decoder.thumbnailPath(selected)));QVERIFY(QFileInfo::exists(decoder.thumbnailPath(outside)));QVERIFY(QFileInfo::exists(decoder.thumbnailPath(protectedEntry)));
        QCOMPARE(catalog.roots().size(),2);QCOMPARE(catalog.exclusions(),exclusions);
        QVERIFY(QFileInfo::exists(child+"-moved/selected.hdr"));QVERIFY(QFileInfo::exists(child+"-moved/excluded/protected.hdr"));QVERIFY(QFileInfo::exists(other+"-moved/outside.hdr"));
    }
    void explicitRefreshRetiresReadDeniedDirectory() {
        QTemporaryDir tmp;Catalog catalog(tmp.filePath("data"));QVERIFY(catalog.open());
        const auto root=tmp.filePath("library"),denied=root+"/denied";QVERIFY(QDir().mkpath(denied));catalog.addRoot(root);
        const auto cacheRoot=tmp.filePath("HDRShelf-cache-v1");QVERIFY(CacheStore::prepare(cacheRoot));DecodeService decoder(CacheStore::thumbnails(cacheRoot));
        const auto blocked=add(catalog,decoder,denied+"/blocked.hdr",4),good=add(catalog,decoder,root+"/good.hdr",4);
        struct RestoreAccess {
            std::function<bool()> undo;
            bool restore(){if(!undo)return true;if(!undo())return false;undo={};return true;}
            ~RestoreAccess(){if(!restore())qWarning("Unable to restore temporary scan fixture permissions");}
        } restore;
#ifdef Q_OS_WIN
        auto run=[](const QString &tool,const QStringList &args,QByteArray *output=nullptr){QProcess process;process.start(tool,args);if(!process.waitForStarted(5000))return false;if(!process.waitForFinished(10000)){process.kill();process.waitForFinished(5000);return false;}if(output)*output=process.readAllStandardOutput();return process.exitStatus()==QProcess::NormalExit&&process.exitCode()==0;};
        QByteArray identity;QVERIFY2(run("whoami",{"/user","/fo","csv","/nh"},&identity),"Cannot query SID for temporary ACL fixture");
        const auto sid=QRegularExpression("S-[0-9]+(?:-[0-9]+)+").match(QString::fromLocal8Bit(identity)).captured();QVERIFY(!sid.isEmpty());
        restore.undo=[=]{return run("icacls",{QDir::toNativeSeparators(denied),"/remove:d","*"+sid,"/T","/C","/Q"});};
        QVERIFY2(run("icacls",{QDir::toNativeSeparators(denied),"/deny","*"+sid+":(OI)(CI)(RD)","/Q"}),"Cannot apply temporary ACL read denial");
        const auto native=std::filesystem::path(denied.toStdWString());
#else
        const auto permissions=QFileInfo(denied).permissions();restore.undo=[=]{return QFile::setPermissions(denied,permissions);};
        QVERIFY(QFile::setPermissions(denied,QFileDevice::Permissions{}));
        const auto native=std::filesystem::path(QFile::encodeName(denied).constData());
#endif
        std::error_code error;std::filesystem::directory_iterator probe(native,error);
        if(!error){QVERIFY(restore.restore());QSKIP("Current process bypasses temporary directory read denial");}
        GalleryWindow window(catalog,decoder);window.setReadingPaused(true);window.show();
        auto *refresh=window.findChild<QPushButton*>("refreshButton");QVERIFY(refresh);refresh->click();
        QTRY_COMPARE_WITH_TIMEOUT(catalog.entries().size(),1,10000);QTRY_VERIFY(refresh->isEnabled());
        QCOMPARE(catalog.entries().front().path,good.path);QVERIFY(!QFileInfo::exists(decoder.thumbnailPath(blocked)));QVERIFY(QFileInfo::exists(decoder.thumbnailPath(good)));
        QVERIFY(restore.restore());QFile source(blocked.path);QVERIFY(source.open(QIODevice::ReadOnly));QCOMPARE(source.readAll(),QByteArray("cached gallery fixture"));
    }
    void canceledExplicitRefreshPreservesUnavailableIndexAndCache() {
        QTemporaryDir tmp;Catalog catalog(tmp.filePath("data"));QVERIFY(catalog.open());
        const auto root=tmp.filePath("library");QVERIFY(QDir().mkpath(root));catalog.addRoot(root);
        const auto cacheRoot=tmp.filePath("HDRShelf-cache-v1");QVERIFY(CacheStore::prepare(cacheRoot));DecodeService decoder(CacheStore::thumbnails(cacheRoot));
        const auto entry=add(catalog,decoder,root+"/a.hdr",4,true);QVERIFY(QDir().rename(root,root+"-moved"));
        GalleryWindow window(catalog,decoder);window.setReadingPaused(true);window.show();
        auto *scanner=window.findChild<ScanService*>();QVERIFY(scanner);QSignalSpy finished(scanner,&ScanService::finished);
        // Cancel before queued scan results are delivered, even if its worker has already finished.
        auto *refresh=window.findChild<QPushButton*>("refreshButton");QVERIFY(refresh);refresh->click();scanner->cancel();
        QTRY_COMPARE(finished.count(),1);QVERIFY(finished.front().front().toBool());QTRY_VERIFY(refresh->isEnabled());
        QCOMPARE(catalog.entries().size(),1);QCOMPARE(catalog.entries().front().path,entry.path);QVERIFY(catalog.entries().front().favorite);
        QVERIFY(QFileInfo::exists(decoder.thumbnailPath(entry)));QVERIFY(QFileInfo::exists(root+"-moved/a.hdr"));
    }
    void passiveScanDoesNotRetireUnavailableIndex() {
        QTemporaryDir tmp;Catalog catalog(tmp.filePath("data"));QVERIFY(catalog.open());
        const auto root=tmp.filePath("library");QVERIFY(QDir().mkpath(root));catalog.addRoot(root);
        const auto cacheRoot=tmp.filePath("HDRShelf-cache-v1");QVERIFY(CacheStore::prepare(cacheRoot));DecodeService decoder(CacheStore::thumbnails(cacheRoot));
        const auto entry=add(catalog,decoder,root+"/a.hdr",4,true);QVERIFY(QDir().rename(root,root+"-moved"));
        GalleryWindow window(catalog,decoder);window.setReadingPaused(true);
        auto *scanner=window.findChild<ScanService*>();QVERIFY(scanner);QSignalSpy finished(scanner,&ScanService::finished);
        scanner->start(catalog.roots(),catalog.exclusions(),catalog.entries());QTRY_COMPARE(finished.count(),1);
        QCOMPARE(catalog.entries().size(),1);QVERIFY(catalog.entries().front().favorite);QVERIFY(QFileInfo::exists(decoder.thumbnailPath(entry)));
    }
    void existingLibraryDoesNotScanAutomatically() {
        QTemporaryDir tmp;Catalog catalog(tmp.filePath("data"));QVERIFY(catalog.open());const auto root=tmp.filePath("library");QVERIFY(QDir().mkpath(root));catalog.addRoot(root);QFile source(root+"/new.hdr");QVERIFY(source.open(QIODevice::WriteOnly));source.write("fixture");source.close();DecodeService decoder(tmp.filePath("cache"));GalleryWindow window(catalog,decoder);window.setReadingPaused(true);window.show();QTest::qWait(750);QVERIFY(catalog.entries().isEmpty());window.findChild<QPushButton*>("refreshButton")->click();QTRY_COMPARE(catalog.entries().size(),1);
    }
    void corruptCachedThumbnailIsRegenerated(){
        QTemporaryDir tmp;Catalog catalog(tmp.filePath("data"));QVERIFY(catalog.open());DecodeService decoder(tmp.filePath("cache"));
        const auto path=tmp.filePath("valid.hdr");auto output=OIIO::ImageOutput::create(path.toStdString());QVERIFY(output);OIIO::ImageSpec spec(4,2,3,OIIO::TypeDesc::FLOAT);QVERIFY(output->open(path.toStdString(),spec));QVector<float> pixels(24,.5f);QVERIFY(output->write_image(OIIO::TypeDesc::FLOAT,pixels.constData()));QVERIFY(output->close());
        Entry entry;entry.path=normalizedPath(path);entry.version=fileVersion(path);entry.format="hdr";entry.size=QFileInfo(path).size();catalog.upsert({entry});DecodeResult decoded;decoded.path=entry.path;decoded.version=entry.version;decoded.metadata={{"width",4},{"height",2}};catalog.decoded(decoded);
        QFile png(decoder.thumbnailPath(entry));QVERIFY(png.open(QIODevice::WriteOnly));QCOMPARE(png.write("broken PNG"),qint64(10));png.close();
        GalleryWindow window(catalog,decoder);window.show();QTRY_VERIFY_WITH_TIMEOUT(!QImage(decoder.thumbnailPath(entry)).isNull(),5000);QVERIFY(QFile::exists(path));QCOMPARE(fileVersion(path),entry.version);
    }
    void cachedThumbnailChecksWaitForExplicitInvalidation(){
        QTemporaryDir tmp;Catalog catalog(tmp.filePath("data"));QVERIFY(catalog.open());DecodeService decoder(tmp.filePath("cache"));
        const auto entry=add(catalog,decoder,tmp.filePath("cached.hdr"),4096);QSignalSpy started(&decoder,&DecodeService::started);GalleryWindow window(catalog,decoder);window.show();
        auto *view=window.findChild<QListView*>("galleryView");QTRY_COMPARE(view->model()->rowCount(),1);QVERIFY(!view->model()->index(0,0).data(Qt::DecorationRole).value<QPixmap>().isNull());QTest::qWait(150);QCOMPARE(started.count(),0);
        QVERIFY(QFile::remove(decoder.thumbnailPath(entry)));
        // Browsing keeps the existing cache snapshot; an explicit reset checks disk again.
        auto *search=window.findChild<QLineEdit*>("searchEdit");QVERIFY(search);
        for(int i=0;i<3;++i){search->setText(i%2?"":"cached");QTest::qWait(250);}
        QCOMPARE(started.count(),0);window.resetThumbnailScheduling();QTRY_VERIFY_WITH_TIMEOUT(started.count()>0,5000);
    }
    void generatedThumbnailRecoversAfterEvictionAndCorruption(){
        QTemporaryDir tmp;Catalog catalog(tmp.filePath("data"));QVERIFY(catalog.open());DecodeService decoder(tmp.filePath("cache"));
        const auto path=tmp.filePath("generated.hdr");auto output=OIIO::ImageOutput::create(path.toStdString());QVERIFY(output);OIIO::ImageSpec spec(4,2,3,OIIO::TypeDesc::FLOAT);QVERIFY(output->open(path.toStdString(),spec));QVector<float> pixels(24,.5f);QVERIFY(output->write_image(OIIO::TypeDesc::FLOAT,pixels.constData()));QVERIFY(output->close());
        Entry entry;entry.path=normalizedPath(path);entry.version=fileVersion(path);entry.format="hdr";entry.size=QFileInfo(path).size();catalog.upsert({entry});
        QImage large(1024,1024,QImage::Format_RGB32);large.fill(Qt::darkCyan);for(int i=0;i<17;++i){const auto filler=add(catalog,decoder,tmp.filePath(QString("filler_%1.hdr").arg(i)),1024);QVERIFY(large.save(decoder.thumbnailPath(filler)));}
        GalleryWindow window(catalog,decoder);window.show();QTRY_VERIFY_WITH_TIMEOUT(!QImage(decoder.thumbnailPath(entry)).isNull(),5000);QTRY_VERIFY(window.readsIdle());
        auto *view=window.findChild<QListView*>("galleryView");auto *model=static_cast<GalleryModel*>(static_cast<QSortFilterProxyModel*>(view->model())->sourceModel());int target=-1;for(int row=0;row<model->rowCount();++row)if(model->entry(row).path==entry.path)target=row;QVERIFY(target>=0);QVERIFY(!model->index(target).data(Qt::DecorationRole).value<QPixmap>().isNull());
        QFile png(decoder.thumbnailPath(entry));QVERIFY(png.open(QIODevice::WriteOnly));QCOMPARE(png.write("broken PNG"),qint64(10));png.close();
        // Load more than the real 64 MiB image cache, without resetting attempted jobs.
        for(int row=0;row<model->rowCount();++row)if(row!=target)QVERIFY(!model->index(row).data(Qt::DecorationRole).value<QPixmap>().isNull());
        QVERIFY(model->index(target).data(Qt::DecorationRole).value<QPixmap>().isNull());QTRY_VERIFY_WITH_TIMEOUT(!QImage(decoder.thumbnailPath(entry)).isNull(),5000);QCOMPARE(fileVersion(path),entry.version);
    }
    void corruptThumbnailWithInvalidSourceDoesNotRetryForever(){
        QTemporaryDir tmp;Catalog catalog(tmp.filePath("data"));QVERIFY(catalog.open());DecodeService decoder(tmp.filePath("cache"));const auto entry=add(catalog,decoder,tmp.filePath("invalid.hdr"),4096);
        QFile png(decoder.thumbnailPath(entry));QVERIFY(png.open(QIODevice::WriteOnly));QCOMPARE(png.write("broken PNG"),qint64(10));png.close();QSignalSpy started(&decoder,&DecodeService::started);
        GalleryWindow window(catalog,decoder);window.show();QTRY_COMPARE_WITH_TIMEOUT(catalog.entries().front().status,QString("corrupt"),5000);QCOMPARE(started.count(),1);
        auto *view=window.findChild<QListView*>("galleryView");for(int i=0;i<3;++i){view->viewport()->update();QTest::qWait(100);}QCOMPARE(started.count(),1);QCOMPARE(fileVersion(entry.path),entry.version);
    }
    void tenThousandFilterLatency() {
        QTemporaryDir tmp;DecodeService decoder(tmp.filePath("cache"));GalleryModel model(decoder);GalleryFilter proxy;
        Entries entries;for(int i=0;i<10000;++i){Entry e;e.path=QString("/library/group%1/item_%2.exr").arg(i%10).arg(i);e.format="exr";e.width=4096;e.height=2048;e.size=i;e.status="ready";entries<<e;}
        model.setEntries(entries);proxy.setSourceModel(&model);proxy.setSort(GalleryFilter::Name,Qt::AscendingOrder);
        QVector<qint64> times;for(int i=0;i<30;++i){QElapsedTimer timer;timer.start();proxy.setFilters(QString("group%1/").arg(i%10),"exr","/library",2,false,1);QCOMPARE(proxy.rowCount(),1000);times<<timer.nsecsElapsed();}
        std::sort(times.begin(),times.end());qInfo()<<"10,000 synthetic model records filter p95 ms:"<<times[28]/1e6;
        // A generous guard catches accidental blocking I/O; target timings are recorded, not universal hardware guarantees.
        QVERIFY(times[28]<1000000000LL);
    }
    void backgroundDecodeSurvivesBadFile() {
        QTemporaryDir tmp;const auto root=tmp.filePath(QString::fromUtf8("素材 空格"));QVERIFY(QDir().mkpath(root));
        auto output=OIIO::ImageOutput::create((root+"/good.hdr").toStdString());QVERIFY(output);
        OIIO::ImageSpec spec(4,2,3,OIIO::TypeDesc::FLOAT);QVERIFY(output->open((root+"/good.hdr").toStdString(),spec));
        float pixels[24];std::fill(std::begin(pixels),std::end(pixels),.5f);QVERIFY(output->write_image(OIIO::TypeDesc::FLOAT,pixels));QVERIFY(output->close());
        QFile bad(root+"/bad.exr");QVERIFY(bad.open(QIODevice::WriteOnly));bad.write("not an EXR");bad.close();
        Catalog catalog(tmp.filePath("data"));QVERIFY(catalog.open());catalog.addRoot(root);DecodeService decoder(tmp.filePath("cache"));
        GalleryWindow window(catalog,decoder);window.show();
        QVERIFY(!window.findChild<QCheckBox*>("backgroundDecode"));
        window.findChild<QPushButton*>("refreshButton")->click();
        auto completed=[&] {const auto entries=catalog.entries();return entries.size()==2 && std::all_of(entries.begin(),entries.end(),[](const Entry &e){return e.status!="pending";});};
        QTRY_VERIFY_WITH_TIMEOUT(completed(),20000);
        int ready=0,errors=0;for(const auto &e:catalog.entries()) {if(e.status=="ready"){++ready;QCOMPARE(e.width,4);QVERIFY(QFile::exists(decoder.thumbnailPath(e)));}else{++errors;QVERIFY(!e.error.isEmpty());}}
        QCOMPARE(ready,1);QCOMPARE(errors,1);
    }
    void removedDirectoryReaddedWithCachedThumbnail() {
        QTemporaryDir tmp;const auto root=tmp.filePath("library");QVERIFY(QDir().mkpath(root));
        const auto path=root+"/sample.hdr";auto out=OIIO::ImageOutput::create(path.toStdString());QVERIFY(out);
        OIIO::ImageSpec spec(4,2,3,OIIO::TypeDesc::FLOAT);QVERIFY(out->open(path.toStdString(),spec));
        QVector<float> pixels(24,.5f);QVERIFY(out->write_image(OIIO::TypeDesc::FLOAT,pixels.constData()));QVERIFY(out->close());
        Catalog catalog(tmp.filePath("data"));QVERIFY(catalog.open());catalog.addRoot(root);DecodeService decoder(tmp.filePath("cache"));
        GalleryWindow window(catalog,decoder);window.show();auto *view=window.findChild<QListView*>("galleryView");
        window.findChild<QPushButton*>("refreshButton")->click();
        auto ready=[&]{auto rows=catalog.entries();return rows.size()==1&&rows[0].status=="ready";};
        QTRY_VERIFY_WITH_TIMEOUT(ready(),20000);const auto e=catalog.entries().front();QVERIFY(QFile::exists(decoder.thumbnailPath(e)));
        catalog.removeRoot(root);QTRY_COMPARE(view->model()->rowCount(),0);QVERIFY(QFile::exists(e.path));
        catalog.addRoot(root);catalog.upsert({e});QCOMPARE(catalog.entries().front().status,QString("pending"));
        QTRY_VERIFY_WITH_TIMEOUT(ready(),20000);QCOMPARE(catalog.entries().front().width,4);
    }
    void pauseStopsVisibleReadsAndResumes() {
        QTemporaryDir tmp;Catalog catalog(tmp.filePath("data"));QVERIFY(catalog.open());DecodeService decoder(tmp.filePath("cache"));
        const auto root=tmp.filePath("library");QVERIFY(QDir().mkpath(root));catalog.addRoot(root);
        const auto path=root+"/sample.hdr";auto out=OIIO::ImageOutput::create(path.toStdString());QVERIFY(out);
        OIIO::ImageSpec spec(4,2,3,OIIO::TypeDesc::FLOAT);QVERIFY(out->open(path.toStdString(),spec));QVector<float> pixels(24,.5f);QVERIFY(out->write_image(OIIO::TypeDesc::FLOAT,pixels.constData()));QVERIFY(out->close());
        Entry e;e.path=normalizedPath(path);e.version=fileVersion(e.path);e.format="hdr";catalog.upsert({e});
        GalleryWindow window(catalog,decoder);auto *pause=window.findChild<QPushButton*>("pauseReadingButton");QVERIFY(pause);pause->click();window.show();
        QSignalSpy started(&decoder,&DecodeService::started);QTest::qWait(850);
        QCOMPARE(started.count(),0);QVERIFY(window.readingPaused());QCOMPARE(catalog.entries().front().status,QString("pending"));QVERIFY(!QFile::exists(decoder.thumbnailPath(e)));
        pause->click();QVERIFY(!window.readingPaused());QTRY_COMPARE_WITH_TIMEOUT(catalog.entries().front().status,QString("ready"),20000);
        // Pause also terminates an already dispatched request and makes it eligible for resume.
        window.setReadingPaused(true);QFile::remove(decoder.thumbnailPath(e));catalog.setStatus(e.path,"pending",{});window.resetThumbnailScheduling();
        auto connection=connect(&decoder,&DecodeService::started,&window,[&](quint64){window.setReadingPaused(true);});
        window.setReadingPaused(false);QTRY_VERIFY_WITH_TIMEOUT(window.readingPaused(),10000);disconnect(connection);QTest::qWait(150);QCOMPARE(catalog.entries().front().status,QString("pending"));
        window.setReadingPaused(false);QTRY_COMPARE_WITH_TIMEOUT(catalog.entries().front().status,QString("ready"),20000);
    }
    void bulkFavoritesCoalesceDetails_data() {
        QTest::addColumn<int>("count");QTest::newRow("1000")<<1000;QTest::newRow("10000")<<10000;
    }
    void bulkFavoritesCoalesceDetails() {
        QFETCH(int,count);QTemporaryDir tmp;Catalog catalog(tmp.filePath("data"));QVERIFY(catalog.open());
        const auto root=tmp.filePath("library");QVERIFY(QDir().mkpath(root));catalog.addRoot(root);
        Entries entries;for(int i=0;i<count;++i){Entry e;e.path=normalizedPath(root+QString("/%1.hdr").arg(i,5,10,QChar('0')));e.version="fixture";entries<<e;}catalog.upsert(entries);
        DecodeService decoder(tmp.filePath("cache"));GalleryWindow window(catalog,decoder);window.setReadingPaused(true);
        auto *view=window.findChild<QListView*>("galleryView");auto *filter=qobject_cast<QSortFilterProxyModel*>(view->model());
        auto *details=window.findChild<QTextEdit*>("detailsPanel");QVERIFY(filter&&details);
        view->selectAll();QCOMPARE(view->selectionModel()->selectedIndexes().size(),count);
        QSignalSpy modelChanges(filter->sourceModel(),&QAbstractItemModel::dataChanged),detailChanges(details,&QTextEdit::textChanged);
        auto *favorite=window.findChild<QAction*>("favoriteAction"),*unfavorite=window.findChild<QAction*>("unfavoriteAction");QVERIFY(favorite&&unfavorite);
        for(auto *action:{favorite,unfavorite}) {
            modelChanges.clear();detailChanges.clear();action->trigger();
            QTRY_COMPARE(modelChanges.count(),1);QTRY_VERIFY(!detailChanges.isEmpty());
            QVERIFY2(detailChanges.count()<=2,"Bulk action must not rewrite details once per selected row");
            QCOMPARE(view->selectionModel()->selectedIndexes().size(),count);
            for(const auto &e:catalog.entries())QCOMPARE(e.favorite,action==favorite);
        }
        // Dynamic favorite filtering must still remove unfavorited rows.
        favorite->trigger();QTRY_VERIFY(static_cast<GalleryModel*>(filter->sourceModel())->entry(0).favorite);
        window.findChild<QCheckBox*>("favoriteFilter")->setChecked(true);view->selectAll();unfavorite->trigger();
        QTRY_COMPARE(view->model()->rowCount(),0);
    }
    void selectedRefreshIsDeferredAndCancelable() {
        QTemporaryDir tmp;Catalog catalog(tmp.filePath("data"));QVERIFY(catalog.open());
        const auto root=tmp.filePath("library");QVERIFY(QDir().mkpath(root));catalog.addRoot(root);
        const auto cacheRoot=tmp.filePath("HDRShelf-cache-v1");QVERIFY(CacheStore::prepare(cacheRoot));
        Entries entries;for(int i=0;i<1000;++i){Entry e;e.path=normalizedPath(root+QString("/missing-%1.hdr").arg(i));e.version="fixture";entries<<e;}catalog.upsert(entries);
        DecodeService decoder(CacheStore::thumbnails(cacheRoot));GalleryWindow window(catalog,decoder);window.setReadingPaused(true);
        auto *view=window.findChild<QListView*>("galleryView");view->selectAll();auto *retry=window.findChild<QAction*>("refreshSelectedAction");QVERIFY(retry);
        QSignalSpy changes(&catalog,&Catalog::changed);retry->trigger();
        QCOMPARE(changes.count(),0);QVERIFY(!window.readsIdle());
        window.setReadingPaused(true);QTRY_VERIFY(window.readsIdle());QCOMPARE(changes.count(),0);
        for(const auto &e:catalog.entries())QCOMPARE(e.status,QString("pending"));
        int heartbeats=0;QTimer heartbeat;heartbeat.setInterval(0);connect(&heartbeat,&QTimer::timeout,&window,[&]{++heartbeats;});heartbeat.start();
        retry->trigger();QCOMPARE(changes.count(),0);
        QTRY_COMPARE_WITH_TIMEOUT(changes.count(),1,10000);QTRY_VERIFY(window.readsIdle());
        QVERIFY(heartbeats>0);QVERIFY(window.readingPaused());
        for(const auto &e:catalog.entries()){QCOMPARE(e.status,QString("missing"));QCOMPARE(e.version,QString("fixture"));}
        // A pending refresh must not recreate index rows removed by the user.
        retry->trigger();catalog.removeRoot(root);QTRY_VERIFY(window.readsIdle());QVERIFY(catalog.entries().isEmpty());
    }
    void selectedRefreshBlocksNewScan() {
        QTemporaryDir tmp;Catalog catalog(tmp.filePath("data"));QVERIFY(catalog.open());
        const auto root=tmp.filePath("library"),cache=tmp.filePath("HDRShelf-cache-v1");QVERIFY(QDir().mkpath(root));QVERIFY(CacheStore::prepare(cache));catalog.addRoot(root);
        DecodeService decoder(CacheStore::thumbnails(cache));add(catalog,decoder,root+"/one.hdr",4);
        GalleryWindow window(catalog,decoder);window.setReadingPaused(true);window.findChild<QListView*>("galleryView")->selectAll();
        QSignalSpy progress(window.findChild<ScanService*>(),&ScanService::progress);
        auto *scan=window.findChild<QPushButton*>("refreshButton");
        window.findChild<QAction*>("refreshSelectedAction")->trigger();QVERIFY(!scan->isEnabled());
        emit scan->clicked();QTRY_VERIFY(window.readsIdle());QCOMPARE(progress.size(),0);QVERIFY(scan->isEnabled());
    }
    void selectedRefreshWaitsForScanDrain() {
        QTemporaryDir tmp;Catalog catalog(tmp.filePath("data"));QVERIFY(catalog.open());
        const auto root=tmp.filePath("library"),cache=tmp.filePath("HDRShelf-cache-v1");
        QVERIFY(QDir().mkpath(root));QVERIFY(CacheStore::prepare(cache));catalog.addRoot(root);
        for(int i=0;i<70;++i){QFile f(root+QString("/%1.hdr").arg(i));QVERIFY(f.open(QIODevice::WriteOnly));f.write("old fixture");}
        Entry e;e.path=normalizedPath(root+"/0.hdr");e.version=fileVersion(e.path);e.format="hdr";catalog.upsert({e});
        DecodeService decoder(CacheStore::thumbnails(cache));GalleryWindow window(catalog,decoder);window.setReadingPaused(true);
        auto *view=window.findChild<QListView*>("galleryView");view->selectAll();
        auto *scanner=window.findChild<ScanService*>();QVERIFY(scanner);
        const auto currentVersion=[&]{for(const auto &row:catalog.entries())if(row.path==e.path)return row.version;return QString();};
        bool requested=false;
        connect(scanner,&ScanService::progress,&window,[&](int,int) {
            if(requested)return;
            requested=true;
            QVERIFY(scanner->busy());
            QFile f(e.path);
            QVERIFY(f.open(QIODevice::WriteOnly|QIODevice::Truncate));
            QCOMPARE(f.write("new longer fixture"),qint64(18));
            f.close();
            window.findChild<QAction*>("refreshSelectedAction")->trigger();
            QCOMPARE(currentVersion(),e.version);
            QVERIFY(!window.readsIdle());
        });
        QSignalSpy finished(scanner,&ScanService::finished);
        window.findChild<QPushButton*>("refreshButton")->click();
        QTRY_COMPARE(finished.size(),1);QVERIFY(finished.front().front().toBool());
        QVERIFY(requested);
        QTRY_COMPARE(currentVersion(),fileVersion(e.path));QTRY_VERIFY(window.readsIdle());
        QVERIFY(QFile::exists(e.path));QVERIFY(window.readingPaused());
    }
    void selectedRefreshRunsWhilePaused() {
        QTemporaryDir tmp;Catalog catalog(tmp.filePath("data"));QVERIFY(catalog.open());const auto cacheRoot=tmp.filePath("HDRShelf-cache-v1");QVERIFY(CacheStore::prepare(cacheRoot));DecodeService decoder(CacheStore::thumbnails(cacheRoot));
        const auto root=tmp.filePath("library");QVERIFY(QDir().mkpath(root));catalog.addRoot(root);
        const auto path=root+"/Refresh.HDR";
        auto write=[&](int width){auto out=OIIO::ImageOutput::create(path.toStdString());if(!out)return false;OIIO::ImageSpec spec(width,2,3,OIIO::TypeDesc::FLOAT);QVector<float> pixels(width*2*3,.5f);return out->open(path.toStdString(),spec)&&out->write_image(OIIO::TypeDesc::FLOAT,pixels.constData())&&out->close();};
        QVERIFY(write(4));Entry e;e.path=normalizedPath(path);e.version=fileVersion(path);e.format="hdr";catalog.upsert({e});
        GalleryWindow window(catalog,decoder);window.setReadingPaused(true);window.show();
        auto *view=window.findChild<QListView*>("galleryView");auto *refresh=window.findChild<QPushButton*>("retryButton");QVERIFY(refresh);QCOMPARE(refresh->text(),QString("刷新所选"));
        QSignalSpy started(&decoder,&DecodeService::started);QTest::qWait(700);QCOMPARE(started.count(),0);
        auto select=[&]{view->selectionModel()->select(view->model()->index(0,0),QItemSelectionModel::ClearAndSelect);};
        select();refresh->click();QTRY_COMPARE_WITH_TIMEOUT(catalog.entries().front().status,QString("ready"),20000);QCOMPARE(catalog.entries().front().width,4);QVERIFY(window.readingPaused());
        QTRY_VERIFY(window.readsIdle());QTest::qWait(150);select();const int previous=started.count();auto *refreshAction=window.findChild<QAction*>("refreshSelectedAction");QVERIFY(refreshAction);refreshAction->trigger();
        QTRY_VERIFY_WITH_TIMEOUT(started.count()>previous,10000);QTRY_COMPARE_WITH_TIMEOUT(catalog.entries().front().status,QString("ready"),20000);QVERIFY(window.readingPaused());
        QTRY_VERIFY(window.readsIdle());QTest::qWait(150);QVERIFY(write(17));select();refresh->click();
        // A selected refresh is independent of subsequent filters and stays explicitly scoped.
        window.findChild<QLineEdit*>("searchEdit")->setText("no-match");
        QTRY_COMPARE_WITH_TIMEOUT(catalog.entries().front().width,17,20000);QCOMPARE(catalog.entries().front().size,QFileInfo(path).size());QVERIFY(window.readingPaused());
        QVERIFY(QFile::exists(decoder.thumbnailPath(catalog.entries().front())));
    }
    void directoryContextRemovalProtectsSources() {
        QTemporaryDir tmp;Catalog catalog(tmp.filePath("data"));QVERIFY(catalog.open());DecodeService decoder(tmp.filePath("cache"));
        const auto root=tmp.filePath("library"),child=root+"/Child";QVERIFY(QDir().mkpath(child));catalog.addRoot(root);
        auto a=add(catalog,decoder,root+"/a.hdr",4);auto b=add(catalog,decoder,child+"/b.hdr",4);
        GalleryWindow window(catalog,decoder);window.setReadingPaused(true);window.show();auto *tree=window.findChild<QTreeWidget*>("directoryTree");
        auto remove=[&](const QString &path){
            QTreeWidgetItem *found=nullptr;QTreeWidgetItemIterator it(tree);while(*it){if((*it)->data(0,Qt::UserRole).toString()==normalizedPath(path)){found=*it;break;}++it;}if(!found)return false;
            tree->scrollToItem(found);QTimer pump;connect(&pump,&QTimer::timeout,&window,[&]{
                if(auto *box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget())){box->button(QMessageBox::Yes)->click();return;}
                if(auto *menu=qobject_cast<QMenu*>(QApplication::activePopupWidget())){if(!menu->actions().isEmpty()){menu->setActiveAction(menu->actions().front());QTimer::singleShot(0,&window,[]{if(auto *box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget()))box->button(QMessageBox::Yes)->click();});QTest::keyClick(menu,Qt::Key_Return);}}
            });pump.start(20);
            return QMetaObject::invokeMethod(tree,"customContextMenuRequested",Qt::DirectConnection,Q_ARG(QPoint,tree->visualItemRect(found).center()));
        };
        QVERIFY(remove(child));QCOMPARE(catalog.entries().size(),1);QVERIFY(catalog.exclusions().contains(normalizedPath(child)));QVERIFY(QFile::exists(b.path));
        QTest::qWait(150);QVERIFY(remove(root));QVERIFY(catalog.roots().isEmpty());QVERIFY(catalog.entries().isEmpty());QVERIFY(QFile::exists(a.path));QVERIFY(QFile::exists(b.path));
    }
    void previewFromRecentPreservesOrder() {
        QTemporaryDir tmp;Catalog catalog(tmp.filePath("data"));QVERIFY(catalog.open());DecodeService decoder(tmp.filePath("cache"));
        const auto root=tmp.filePath("library");QVERIFY(QDir().mkpath(root));catalog.addRoot(root);
        auto a=add(catalog,decoder,root+"/a.hdr",4);auto b=add(catalog,decoder,root+"/b.hdr",4);catalog.recordPreview(a.path);catalog.recordPreview(b.path);
        GalleryWindow window(catalog,decoder);window.setReadingPaused(true);window.show();
        auto *view=window.findChild<QListView*>("galleryView");auto *recent=window.findChild<QPushButton*>("recentButton");recent->click();
        QCOMPARE(view->model()->index(0,0).data().toString(),QString("b.hdr"));
        QVERIFY(QMetaObject::invokeMethod(view,"doubleClicked",Qt::DirectConnection,Q_ARG(QModelIndex,view->model()->index(1,0))));
        auto *preview=window.findChild<PreviewDialog*>();QVERIFY(preview);
        // Exercise the successful-presentation callback independently of native decoder timing.
        QVERIFY(QMetaObject::invokeMethod(preview,"imageDisplayed",Qt::DirectConnection,Q_ARG(int,0)));
        QCOMPARE(catalog.recentPaths(),QStringList({b.path,a.path}));QTest::qWait(150);QCOMPARE(view->model()->index(0,0).data().toString(),QString("b.hdr"));
        preview->close();
    }
    void thumbnailPoolBenchmark(){
        QTemporaryDir tmp;const auto root=tmp.filePath("pool");QVERIFY(QDir().mkpath(root));
        for(int i=0;i<8;++i){const auto path=root+QString("/%1.exr").arg(i);auto out=OIIO::ImageOutput::create(path.toStdString());QVERIFY(out);OIIO::ImageSpec spec(256,128,3,OIIO::TypeDesc::HALF);QVERIFY(out->open(path.toStdString(),spec));QVector<float> pixels(256*128*3,.5f);QVERIFY(out->write_image(OIIO::TypeDesc::FLOAT,pixels.constData()));QVERIFY(out->close());}
        for(int workers:{4}){
            Catalog catalog(tmp.filePath(QString("data%1").arg(workers)));QVERIFY(catalog.open());catalog.addRoot(root);DecodeService decoder(tmp.filePath(QString("cache%1").arg(workers)));
            GalleryWindow window(catalog,decoder);QVERIFY(!window.findChild<QComboBox*>("concurrencyCombo"));window.show();
            window.findChild<QPushButton*>("refreshButton")->click();
            int peak=0;QTimer sample;connect(&sample,&QTimer::timeout,&window,[&]{peak=std::max(peak,window.property("activeDecodeTasks").toInt());});sample.start(10);
            QElapsedTimer timer;timer.start();auto done=[&]{auto entries=catalog.entries();return entries.size()==8&&std::all_of(entries.begin(),entries.end(),[](const Entry &e){return e.status=="ready";});};
            QTRY_VERIFY_WITH_TIMEOUT(done(),30000);qInfo()<<"8 synthetic 256x128 EXR thumbnails workers"<<workers<<"elapsed ms"<<timer.elapsed()<<"peak active"<<peak;
            QCOMPARE(peak,4);
        }
    }
    void settingsThemeSwitchesImmediatelyAndPersists() {
        QTemporaryDir tmp;Catalog catalog(tmp.filePath("data"));QVERIFY(catalog.open());DecodeService decoder(tmp.filePath("cache"));GalleryWindow window(catalog,decoder);window.setReadingPaused(true);
        const auto previous=themeMode();setThemeMode(ThemeMode::Dark);
        {
            CacheSettingsDialog dialog(window);dialog.show();auto *combo=dialog.findChild<QComboBox*>("themeModeCombo");QVERIFY(combo);QCOMPARE(combo->currentText(),QString("深色"));
            for(const auto mode:{ThemeMode::Light,ThemeMode::System,ThemeMode::Dark}) {
                combo->setCurrentIndex(combo->findData(int(mode)));QCOMPARE(themeMode(),mode);
                if(mode!=ThemeMode::System)QCOMPARE(ui::isDarkTheme(),mode==ThemeMode::Dark);
                const auto capture=qEnvironmentVariable("HDRSHELF_SETTINGS_THEME_DIR");if(!capture.isEmpty()){QDir().mkpath(capture);QTest::qWait(100);QVERIFY(dialog.grab().save(capture+QString("/settings-%1.png").arg(int(mode))));}
            }
            combo->setCurrentIndex(combo->findData(int(ThemeMode::Light)));
        }
        CacheSettingsDialog reopened(window);QCOMPARE(reopened.findChild<QComboBox*>("themeModeCombo")->currentText(),QString("浅色"));setThemeMode(previous);
    }
    void cacheLocationAndClear() {
        QTemporaryDir tmp;const auto root=tmp.filePath("HDRShelf-cache-v1");QString error;QVERIFY2(CacheStore::prepare(root,&error),qPrintable(error));
        Catalog catalog(tmp.filePath("data"));QVERIFY(catalog.open());DecodeService decoder(CacheStore::thumbnails(root));
        const auto entry=add(catalog,decoder,tmp.filePath("source.hdr"),64,true);catalog.recordPreview(entry.path);
        GalleryWindow window(catalog,decoder);window.setReadingPaused(true);window.show();
        CacheSettingsDialog dialog(window);dialog.show();auto *path=dialog.findChild<QLineEdit*>("cacheParentEdit");auto *apply=dialog.findChild<QPushButton*>("applyCacheButton");auto *clear=dialog.findChild<QPushButton*>("clearCacheButton");QVERIFY(path&&apply&&clear);
        const auto parent=tmp.filePath("chosen");path->setText(parent);apply->click();
        const auto target=parent+"/HDRShelf-cache-v1";QTRY_COMPARE_WITH_TIMEOUT(window.cacheDirectory(),CacheStore::thumbnails(target),10000);QTRY_VERIFY(apply->isEnabled());
        QCOMPARE(QSettings().value("cache/parent").toString(),parent);
        const auto knownRoots=QSettings().value("cache/knownRoots").toStringList();
        QVERIFY(knownRoots.contains(root));QVERIFY(knownRoots.contains(target));
        QFile png(decoder.thumbnailPath(entry));QVERIFY(png.open(QIODevice::WriteOnly));png.write("temporary cached bytes");png.close();
        QFile unrelated(parent+"/keep.exr");QVERIFY(unrelated.open(QIODevice::WriteOnly));unrelated.write("source stays");unrelated.close();
        clear->click();QTRY_VERIFY_WITH_TIMEOUT(clear->isEnabled(),10000);QVERIFY(!QFile::exists(png.fileName()));QVERIFY(window.readingPaused());
        QVERIFY(QFile::exists(entry.path));QVERIFY(QFile::exists(unrelated.fileName()));QVERIFY(catalog.entries().first().favorite);QCOMPARE(catalog.recentPaths(),QStringList{entry.path});
        QVERIFY(QFile::exists(CacheStore::thumbnails(root)+"/"+QFileInfo(png.fileName()).fileName()));
        const auto screenshot=qEnvironmentVariable("HDRSHELF_CACHE_SCREENSHOT");if(!screenshot.isEmpty())dialog.grab().save(screenshot);
    }
    void resetSettingsConfirmationWaitsWithoutDeletingData() {
        QTemporaryDir tmp;QVERIFY(tmp.isValid());
        const auto cacheRoot=tmp.filePath("HDRShelf-cache-v1"),library=tmp.filePath("library");
        QVERIFY(CacheStore::prepare(cacheRoot));QVERIFY(QDir().mkpath(library));
        Catalog catalog(tmp.filePath("data"));QVERIFY(catalog.open());catalog.addRoot(library);
        DecodeService decoder(CacheStore::thumbnails(cacheRoot));
        const auto entry=add(catalog,decoder,library+"/source.hdr",64,true);catalog.recordPreview(entry.path);
        GalleryWindow window(catalog,decoder);window.setReadingPaused(true);window.show();
        CacheSettingsDialog dialog(window);dialog.show();
        auto *reset=dialog.findChild<QPushButton*>("resetApplicationButton");QVERIFY(reset);
        QSignalSpy requested(&window,&GalleryWindow::resetRequested);
        bool defaultIsCancel=false,answerFound=false;
        auto answerRole=QMessageBox::RejectRole;
        QTimer answer;answer.setInterval(10);
        connect(&answer,&QTimer::timeout,&dialog,[&]{
            auto *box=dialog.findChild<QMessageBox*>("resetApplicationConfirmation");
            if(!box||!box->isVisible())return;
            answer.stop();
            defaultIsCancel=box->defaultButton()&&box->buttonRole(box->defaultButton())==QMessageBox::RejectRole;
            for(auto *button:box->buttons())if(box->buttonRole(button)==answerRole){answerFound=true;button->click();return;}
            box->reject(); // A missing role must fail the test without leaving a modal loop open.
        });
        answer.start();reset->click();
        QVERIFY(answerFound);QVERIFY(defaultIsCancel);QCOMPARE(requested.count(),0);QVERIFY(!window.fileOperationsBusy());QVERIFY(dialog.isVisible());
        QCOMPARE(catalog.roots(),QStringList{normalizedPath(library)});QCOMPARE(catalog.entries().size(),1);QVERIFY(catalog.entries().front().favorite);
        QCOMPARE(catalog.recentPaths(),QStringList{entry.path});QVERIFY(QFileInfo::exists(entry.path));QVERIFY(QFileInfo::exists(decoder.thumbnailPath(entry)));
        bool readyAtSignal=false,busyAtSignal=false,acceptedAtSignal=false,preservedAtSignal=false;
        connect(&window,&GalleryWindow::resetRequested,&dialog,[&]{
            readyAtSignal=window.resetReady()&&window.readsIdle();busyAtSignal=window.fileOperationsBusy();acceptedAtSignal=dialog.result()==QDialog::Accepted;
            const auto entries=catalog.entries();preservedAtSignal=entries.size()==1&&entries.front().favorite&&catalog.recentPaths()==QStringList{entry.path}&&QFileInfo::exists(entry.path);
        });
        // Exercise cancellation of a real scan over temporary data. Main's
        // destructive reset handler is deliberately not connected in this test.
        auto *scan=window.findChild<QPushButton*>("refreshButton");QVERIFY(scan);scan->click();QVERIFY(!scan->isEnabled());
        answerRole=QMessageBox::DestructiveRole;answerFound=false;defaultIsCancel=false;answer.start();reset->click();
        QVERIFY(answerFound);QVERIFY(defaultIsCancel);QVERIFY(window.fileOperationsBusy());
        QTRY_COMPARE_WITH_TIMEOUT(requested.count(),1,10000);
        QVERIFY(readyAtSignal);QVERIFY(busyAtSignal);QVERIFY(acceptedAtSignal);QVERIFY(preservedAtSignal);QVERIFY(!dialog.isVisible());
        QFile source(entry.path);QVERIFY(source.open(QIODevice::ReadOnly));QCOMPARE(source.readAll(),QByteArray("cached gallery fixture"));source.close();
        window.setFileOperationsBusy(false);window.close();
    }
    void searchAndStableRefresh() {
        QTemporaryDir tmp;Catalog catalog(tmp.filePath("data"));QVERIFY(catalog.open());
        const auto root=tmp.filePath("素材 空格");QVERIFY(QDir().mkpath(root));catalog.addRoot(root);
        DecodeService decoder(tmp.filePath("cache"));
        auto a=add(catalog,decoder,root+"/studio.hdr",4096,true);
        add(catalog,decoder,root+"/sunset.exr",8192);
        add(catalog,decoder,root+"/forest.hdr",2048);
        GalleryWindow window(catalog,decoder);window.show();
        auto view=window.findChild<QListView*>("galleryView");QVERIFY(view);
        auto search=window.findChild<QLineEdit*>("searchEdit");QVERIFY(search);
        QTRY_COMPARE(view->model()->rowCount(),3);
        search->setText("SUNSET");QTRY_COMPARE(view->model()->rowCount(),1);
        search->setText("素材 空格");QTRY_COMPARE(view->model()->rowCount(),3);
        search->setText("no-match");QTRY_COMPARE(view->model()->rowCount(),0);
        search->clear();QTRY_COMPARE(view->model()->rowCount(),3);
        QTRY_VERIFY(view->visualRect(view->model()->index(0,0)).height()>150);
        if(qEnvironmentVariableIsSet("HDRSHELF_GALLERY_4K")){const double dpr=window.devicePixelRatioF();window.resize(qRound(3840/dpr),qRound(2160/dpr));QTest::qWait(150);}
        if(!qEnvironmentVariableIsEmpty("HDRSHELF_SCREENSHOT")) window.grab().save(qEnvironmentVariable("HDRSHELF_SCREENSHOT"));
        const auto selected=view->model()->index(0,0);
        view->selectionModel()->select(selected,QItemSelectionModel::ClearAndSelect);
        const auto label=selected.data().toString();
        catalog.setFavorites({a},false);
        QTest::qWait(350);
        QCOMPARE(view->selectionModel()->selectedIndexes().size(),1);
        QCOMPARE(view->selectionModel()->selectedIndexes().first().data().toString(),label);
    }
};
int main(int argc,char **argv) {
    if(argc==4 && QString::fromLocal8Bit(argv[1])=="--decode") {
        QCoreApplication app(argc,argv);return runWorker(app.arguments()[2],app.arguments()[3]);
    }
    configureGraphics();QApplication app(argc,argv);app.setOrganizationName("HDRShelfTests");app.setApplicationName("GalleryTests");
    QTemporaryDir settings;QSettings::setDefaultFormat(QSettings::IniFormat);QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,settings.path());
    applyTheme(app);
    GalleryTests tests;return QTest::qExec(&tests,argc,argv);
}
#include "test_gallery.moc"
