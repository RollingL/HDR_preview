#include "visual_capture.h"
#include "gallery.h"
#include "theme.h"
#include <QAbstractButton>
#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QMouseEvent>
#include <QScrollBar>
#include <QScrollArea>
#include <QMap>
#include <QSlider>
#include <QTimer>
#include <QStyleHints>
#include <functional>

namespace hdr {
namespace {
void captureScheme(Qt::ColorScheme scheme) {
    setThemeMode(ThemeMode::System);
    auto *hints=QGuiApplication::styleHints();hints->setColorScheme(scheme);
    if(hints->colorScheme()!=scheme)QMetaObject::invokeMethod(hints,"colorSchemeChanged",Qt::DirectConnection,Q_ARG(Qt::ColorScheme,scheme));
}
QJsonObject rectangle(const QRect &r) {return {{"x",r.x()},{"y",r.y()},{"width",r.width()},{"height",r.height()}};}
// Small, valid RGBE sources. All information shown by the app is read by its
// normal scanner and worker process; these are patterns, never mock metadata.
bool writePattern(const QString &path,int variant) {
    if(!QDir().mkpath(QFileInfo(path).absolutePath()))return false;
    QFile file(path);if(!file.open(QIODevice::WriteOnly))return false;
    constexpr int width=192,height=96;
    QByteArray bytes("#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 96 +X 192\n");
    for(int y=0;y<height;++y)for(int x=0;x<width;++x){
        const int checker=((x/24+y/24+variant)%2)*30;
        bytes.append(char(24+(x*170/width+variant*17)%190));
        bytes.append(char(24+(y*160/height+checker+variant*23)%190));
        bytes.append(char(24+((width-x)*130/width+variant*31)%190));
        bytes.append(char(129+(x>140&&y<25?2:0)));
    }
    return file.write(bytes)==bytes.size();
}
class Capture final : public QObject {
public:
    QApplication &app;GalleryWindow &window;Catalog &catalog;DecodeService &decoder;
    QString temporary,output,root;QElapsedTimer elapsed;QTimer poll;
    QJsonArray frames,actions;QStringList errors;int changes=0,starts=0,deliveries=0,stage=0,defaultSize=0;
    bool readingCaptured=false,finishing=false;QListView *view=nullptr;QSlider *slider=nullptr;
    Capture(QApplication &a,GalleryWindow &w,Catalog &c,DecodeService &d,QString temp)
        :QObject(&a),app(a),window(w),catalog(c),decoder(d),temporary(std::move(temp)),output(qEnvironmentVariable("HDRSHELF_VISUAL_CAPTURE_DIR")),root(QDir(temporary).filePath("visual-patterns")) {
        elapsed.start();poll.setInterval(50);
        connect(&catalog,&Catalog::changed,this,[this]{++changes;});
        connect(&decoder,&DecodeService::started,this,[this](quint64){++starts;if(!readingCaptured){readingCaptured=true;QTimer::singleShot(0,this,[this]{capture("reading");});}});
        connect(&decoder,&DecodeService::ready,this,[this](const DecodeResult &r){++deliveries;if(!r.error.isEmpty())errors<<r.error;});
        connect(&poll,&QTimer::timeout,this,[this]{advance();});
        QTimer::singleShot(0,this,[this]{start();});
    }
    QAbstractButton *button(const QString &name) const {
        if(auto *b=window.findChild<QAbstractButton*>(name))return b;
        const QHash<QString,QString> fallbacks{{"inspectorOpenButton","打开完整预览"},{"inspectorFavoriteButton","切换收藏"},{"inspectorCopyButton","复制文件路径"},{"inspectorMenuButton","素材操作"}};
        if(fallbacks.contains(name))for(auto *b:window.findChildren<QAbstractButton*>())if(b->accessibleName()==fallbacks.value(name))return b;
        return nullptr;
    }
    void click(const QString &name){auto *b=button(name);const bool accepted=b&&b->isVisible()&&b->isEnabled();actions.append(QJsonObject{{"action",name},{"visible",b&&b->isVisible()},{"enabled",b&&b->isEnabled()},{"invoked",accepted},{"elapsedMs",elapsed.elapsed()}});if(accepted)b->click();else errors<<"Unavailable action: "+name;}
    QJsonArray inventory() const {
        const QStringList names={"allMaterialsButton","recentButton","favoritesNavButton","duplicatesButton","gridModeButton","listModeButton","smallerThumbnailsButton","largerThumbnailsButton","cacheSettingsButton","addFolderButton","excludeFolderButton","refreshButton","pauseReadingButton","removeFolderButton","favoriteFilter","sortAscendingButton","sortDescendingButton","favoriteButton","unfavoriteButton","retryButton","diagnosticsButton","inspectorOpenButton","inspectorFavoriteButton","inspectorCopyButton","inspectorMenuButton","missingBanner","cancelFileOperationButton"};
        QJsonArray values;for(const auto &name:names){auto *b=button(name);QJsonObject value{{"name",name},{"found",b!=nullptr},{"conditional",name=="missingBanner"||name=="cancelFileOperationButton"}};if(b){const QRect rect(b->mapTo(&window,QPoint()),b->size());value.insert("objectName",b->objectName());value.insert("text",b->text());value.insert("visible",b->isVisible());value.insert("enabled",b->isEnabled());value.insert("checked",b->isChecked());value.insert("clientRect",rectangle(rect));value.insert("containedInWindow",window.rect().contains(rect));}values.append(value);}return values;
    }
    void capture(const QString &name) {
        if(finishing)return;
        QJsonObject f{{"name",name},{"platform",QApplication::platformName()},{"devicePixelRatio",window.devicePixelRatioF()},{"clientRect",rectangle(window.rect())},{"frameGeometry",rectangle(window.frameGeometry())},{"elapsedMs",elapsed.elapsed()},{"paused",window.readingPaused()},{"readsIdle",window.readsIdle()},{"catalogChanges",changes},{"decoderStarted",starts},{"decoderReady",deliveries},{"buttons",inventory()}};
        // Controls inside a deliberately scrolled inspector can leave the viewport.
        // Every ordinary capture must keep all permanent actions on the window.
        if(name!="long-name-path-inspector-bottom")for(const auto &value:f.value("buttons").toArray()){
            const auto item=value.toObject();if(!item.value("found").toBool()||(!item.value("conditional").toBool()&&(!item.value("visible").toBool()||!item.value("containedInWindow").toBool())))errors<<name+": action outside window or missing: "+item.value("name").toString();
        }
        if(view&&view->horizontalScrollBar()->isVisible())errors<<name+": gallery has horizontal scrolling";
        const auto pixmap=window.grab();f.insert("imagePixels",QJsonObject{{"width",pixmap.width()},{"height",pixmap.height()}});const bool saved=pixmap.save(QDir(output).filePath(name+".png"));f.insert("saved",saved);if(!saved)errors<<"Could not save "+name;
        if(view){f.insert("viewMode",view->viewMode()==QListView::IconMode?"grid":"list");f.insert("visibleModelRows",view->model()->rowCount());f.insert("selected",view->selectionModel()->selectedIndexes().size());f.insert("horizontalScrollbarVisible",view->horizontalScrollBar()->isVisible());f.insert("verticalScroll",view->verticalScrollBar()->value());f.insert("verticalScrollMaximum",view->verticalScrollBar()->maximum());f.insert("viewClientRect",rectangle(QRect(view->mapTo(&window,QPoint()),view->size())));f.insert("gridWidth",view->gridSize().width());}
        QJsonObject regions;
        for(const auto *regionName:{"topBar","searchEdit","sidebar","workspace","inspector","assetInspector","inspectorBody","primaryToolbar","filterToolbar","summaryRow","batchToolbar","detailsPanel","inspectorPath"})if(auto *widget=window.findChild<QWidget*>(regionName))regions.insert(regionName,QJsonObject{{"clientRect",rectangle(QRect(widget->mapTo(&window,QPoint()),widget->size()))},{"visible",widget->isVisible()}});
        if(auto *open=button("inspectorOpenButton")){auto *preview=open->parentWidget();regions.insert("inspectorPreview",QJsonObject{{"clientRect",rectangle(QRect(preview->mapTo(&window,QPoint()),preview->size()))},{"visible",preview->isVisible()}});}
        if(auto *inspector=window.findChild<QWidget*>("assetInspector"))if(auto *scroll=inspector->findChild<QScrollArea*>()){regions.insert("inspectorScroll",QJsonObject{{"value",scroll->verticalScrollBar()->value()},{"maximum",scroll->verticalScrollBar()->maximum()},{"viewportClientRect",rectangle(QRect(scroll->viewport()->mapTo(&window,QPoint()),scroll->viewport()->size()))}});}
        f.insert("regions",regions);
        if(view){
            f.insert("viewportClientRect",rectangle(QRect(view->viewport()->mapTo(&window,QPoint()),view->viewport()->size())));
            QJsonArray first,visibleItems;QMap<int,int> rowColumns;
            for(int i=0;i<view->model()->rowCount();++i){const auto index=view->model()->index(i,0);const QRect visual=view->visualRect(index);const QJsonObject item{{"modelRow",i},{"name",index.data().toString()},{"viewportRect",rectangle(visual)},{"clientRect",rectangle(QRect(view->viewport()->mapTo(&window,visual.topLeft()),visual.size()))}};
                if(i<3)first.append(item);if(visual.intersects(view->viewport()->rect())){visibleItems.append(item);++rowColumns[visual.top()];}}
            int columns=0;QJsonArray rows;for(auto it=rowColumns.cbegin();it!=rowColumns.cend();++it){columns=qMax(columns,it.value());rows.append(QJsonObject{{"viewportY",it.key()},{"columns",it.value()}});}
            f.insert("firstThreeItems",first);f.insert("visibleItems",visibleItems);f.insert("visibleRows",rows);f.insert("visibleColumnCount",columns);
        }
        if(slider)f.insert("thumbnailPreference",slider->value());
        QJsonArray entries;for(const auto &e:catalog.entries())entries.append(QJsonObject{{"path",entryDisplayPath(e)},{"status",e.status},{"width",e.width},{"height",e.height},{"size",QString::number(e.size)},{"error",e.error}});f.insert("entries",entries);frames.append(f);
    }
    void later(std::function<void()> action,int delay=160){QTimer::singleShot(delay,this,[this,action=std::move(action)]{if(!finishing)action();});}
    void start(){
        const QString canonicalTemp=QFileInfo(temporary).canonicalFilePath(),canonicalCatalog=QFileInfo(catalog.directory()).canonicalFilePath();
        if(canonicalTemp.isEmpty()||!(canonicalCatalog==canonicalTemp||canonicalCatalog.startsWith(canonicalTemp+"/"))||!catalog.roots().isEmpty()||!catalog.entries().isEmpty()){errors<<"Visual capture requires an empty catalog inside the supplied temporary directory.";finish();return;}
        if(output.isEmpty()||!QDir().mkpath(output)){errors<<"Invalid capture output directory";finish();return;}
        view=window.findChild<QListView*>("galleryView");slider=window.findChild<QSlider*>("thumbnailSize");if(!view||!slider){errors<<"Gallery controls unavailable";finish();return;}defaultSize=slider->value();
        captureScheme(Qt::ColorScheme::Dark);window.resize(1672,940);window.show();window.activateWindow();
        for(int i=0;i<3;++i)if(!writePattern(QDir(root).filePath(QString("pattern-%1.hdr").arg(i+1)),i))errors<<"Cannot create temporary RGBE source";
        if(!errors.isEmpty()){finish();return;}
        catalog.addRoot(root);click("refreshButton");poll.start();
    }
    bool ready(int count) const {
        const auto rows=catalog.entries();if(rows.size()!=count||!window.readsIdle()||view->model()->rowCount()!=count)return false;
        for(const auto &e:rows)if(e.status!="ready"||e.width<=0||e.height<=0||!QFileInfo::exists(decoder.thumbnailPath(e)))return false;
        return true;
    }
    void advance(){
        if(elapsed.elapsed()>30000){errors<<"Timed out awaiting real scanner/decoder completion";finish();return;}
        if(stage==0&&ready(3)){stage=1;poll.stop();later([this]{capture("baseline-unselected");view->selectionModel()->setCurrentIndex(view->model()->index(0,0),QItemSelectionModel::ClearAndSelect);later([this]{capture("baseline-selected");sizeSequence(0);});});}
        else if(stage==2&&ready(27)){stage=3;poll.stop();later([this]{view->scrollToBottom();capture("more-assets-scrolled");selectLongName();});}
    }
    void sizeSequence(int i){
        if(i<2){const QSize size=i==0?QSize(1280,800):QSize(960,680);window.resize(size);later([this,i]{capture(i==0?"window-1280":"window-960");sizeSequence(i+1);});return;}
        window.resize(1672,940);click("listModeButton");later([this]{capture("list");click("gridModeButton");slider->setValue(slider->minimum());later([this]{capture("thumbnails-small");slider->setValue(slider->maximum());later([this]{capture("thumbnails-large");slider->setValue(defaultSize);pauseAndFocus();});});});
    }
    void pauseAndFocus(){
        click("pauseReadingButton");later([this]{capture("paused-reading");click("pauseReadingButton");view->setFocus(Qt::TabFocusReason);const auto rect=view->visualRect(view->model()->index(1,0));QMouseEvent move(QEvent::MouseMove,QPointF(rect.center()),QPointF(view->viewport()->mapToGlobal(rect.center())),Qt::NoButton,Qt::NoButton,Qt::NoModifier);QApplication::sendEvent(view->viewport(),&move);later([this]{capture("keyboard-focus-hover");addMore();});});
    }
    void addMore(){
        for(int i=0;i<24;++i){QString relative=QString("collection/pattern-%1.hdr").arg(i+4,2,10,QChar('0'));if(i==23)relative="long-path/这是用于真实界面验证的较长素材子目录/another-nested-material-directory/very-long-material-name-with-readable-color-pattern-and-中文文件名-27.hdr";if(!writePattern(QDir(root).filePath(relative),i+3))errors<<"Cannot write extra source";}
        stage=2;click("refreshButton");poll.start();
    }
    void selectLongName(){
        for(int i=0;i<view->model()->rowCount();++i){const auto index=view->model()->index(i,0);if(index.data().toString().contains("very-long")){view->selectionModel()->setCurrentIndex(index,QItemSelectionModel::ClearAndSelect);view->scrollTo(index);break;}}
        later([this]{capture("long-name-path");if(auto *inspector=window.findChild<QWidget*>("assetInspector"))if(auto *scroll=inspector->findChild<QScrollArea*>())scroll->verticalScrollBar()->setValue(scroll->verticalScrollBar()->maximum());later([this]{capture("long-name-path-inspector-bottom");themeSequence();});});
    }
    void themeSequence(){
        if(auto *inspector=window.findChild<QWidget*>("assetInspector"))if(auto *scroll=inspector->findChild<QScrollArea*>())scroll->verticalScrollBar()->setValue(0);
        view->selectionModel()->setCurrentIndex(view->model()->index(0,0),QItemSelectionModel::ClearAndSelect);view->scrollToTop();
        captureScheme(Qt::ColorScheme::Light);
        window.setReadingPaused(false);later([this]{capture("light-running");window.setReadingPaused(true);later([this]{capture("light-paused");resizeStress(0);});});
    }
    void resizeStress(int step){
        if(step==40){window.resize(1672,940);later([this]{capture("light-after-resize");captureScheme(Qt::ColorScheme::Dark);later([this]{capture("dark-paused");window.setReadingPaused(false);later([this]{capture("dark-running");finish();});});});return;}
        window.resize(step%2?QSize(1672,940):window.minimumSize());later([this,step]{resizeStress(step+1);},12);
    }
    void finish(){
        if(finishing)return;finishing=true;poll.stop();
        QJsonObject report{{"source","real HDRShelf --smoke-test application; temporary RGBE patterns; normal catalog scan and independent decoder"},{"elapsedMs",elapsed.elapsed()},{"initialThumbnailPreference",defaultSize},{"platform",QApplication::platformName()},{"frames",frames},{"actions",actions},{"catalogChanges",changes},{"decoderStarted",starts},{"decoderReady",deliveries},{"errors",QJsonArray::fromStringList(errors)},{"success",errors.isEmpty()},{"buttonInventoryCount",27}};
        QFile json(QDir(output).filePath("geometry.json"));if(json.open(QIODevice::WriteOnly))json.write(QJsonDocument(report).toJson(QJsonDocument::Indented));else errors<<"Could not save geometry.json";
        QFile status(QDir(output).filePath("status.txt"));if(status.open(QIODevice::WriteOnly)){status.write(errors.isEmpty()?"Capture completed using the real application and real decoded temporary sources.\n":"Capture incomplete.\n");status.write("Button presence, visibility and enabled states are recorded per frame; this is not proof that all actions were functionally exercised.\nNo source deletion or recycle-bin actions were invoked.\n");for(const auto &error:errors)status.write(error.toUtf8()+"\n");}
        app.exit(errors.isEmpty()?0:1);
    }
};
}
void installVisualCapture(QApplication &app,GalleryWindow &window,Catalog &catalog,DecodeService &decoder,const QString &temporaryDirectory){new Capture(app,window,catalog,decoder,temporaryDirectory);}
}
