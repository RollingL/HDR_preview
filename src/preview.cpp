#include "preview.h"
#include "decode.h"
#include <QtConcurrent>
#include <QFutureWatcher>
#include <QGraphicsView>
#include <QGraphicsItem>
#include <QGraphicsScene>
#include <QWheelEvent>
#include <QScrollBar>
#include <QPainter>
#include <QPainterPath>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QPushButton>
#include <QDoubleSpinBox>
#include <QSlider>
#include <QComboBox>
#include <QLabel>
#include <QShortcut>
#include <QFileInfo>
#include <QSignalBlocker>
#include <cmath>
#include <algorithm>
#include <exception>
#include <functional>
namespace hdr {
namespace {
class ImageItem final : public QGraphicsItem {
public:
    QRectF bounds;
    QImage proxy, detail;
    QRect roi;
    QRectF boundingRect() const override { return bounds; }
    void reset(const QSize &size) { prepareGeometryChange(); bounds=QRectF(QPointF(),size); proxy={}; detail={}; roi={}; update(); }
    void paint(QPainter *p,const QStyleOptionGraphicsItem*,QWidget*) override {
        p->setRenderHint(QPainter::SmoothPixmapTransform,true);
        if(!proxy.isNull()) {
            p->save();
            if(!detail.isNull()) { QPainterPath whole,cut;whole.addRect(bounds);cut.addRect(roi);p->setClipPath(whole.subtracted(cut)); }
            p->drawImage(bounds,proxy); p->restore();
        }
        if(!detail.isNull()) p->drawImage(QRectF(roi),detail);
    }
};
class ImageView final : public QGraphicsView {
public:
    std::function<void()> changed;
    bool fitting=true;
    explicit ImageView(QWidget *parent):QGraphicsView(parent) {
        setObjectName("previewView");setDragMode(ScrollHandDrag);setTransformationAnchor(NoAnchor);setResizeAnchor(NoAnchor);
        setViewportUpdateMode(FullViewportUpdate);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        connect(horizontalScrollBar(),&QScrollBar::valueChanged,this,[this]{if(changed)changed();});
        connect(verticalScrollBar(),&QScrollBar::valueChanged,this,[this]{if(changed)changed();});
    }
    void fit() { fitting=true;if(scene()&&!sceneRect().isEmpty())fitInView(sceneRect(),Qt::KeepAspectRatio);if(changed)changed(); }
    void one() { fitting=false;resetTransform();scale(1./devicePixelRatioF(),1./devicePixelRatioF());if(changed)changed(); }
protected:
    void wheelEvent(QWheelEvent *e) override {
        const double delta=e->angleDelta().y()!=0?e->angleDelta().y():e->pixelDelta().y()*4.;
        if(delta==0){e->ignore();return;}
        fitting=false;auto before=mapToScene(e->position().toPoint());
        const double old=transform().m11(),next=std::clamp(old*std::pow(1.0015,delta),0.0001,32.);
        scale(next/old,next/old);auto after=mapToScene(e->position().toPoint());
        auto center=mapToScene(viewport()->rect().center());centerOn(center+before-after);
        if(changed)changed();e->accept();
    }
    void resizeEvent(QResizeEvent *e) override { QGraphicsView::resizeEvent(e);if(fitting)fit();else if(changed)changed(); }
    void drawBackground(QPainter *p,const QRectF &rect) override {
        p->fillRect(rect,QColor(66,66,66));
        double cell=16./std::max(0.0001,transform().m11());
        const qint64 x0=qint64(std::floor(rect.left()/cell)),y0=qint64(std::floor(rect.top()/cell));
        const qint64 x1=qint64(std::ceil(rect.right()/cell)),y1=qint64(std::ceil(rect.bottom()/cell));
        for(auto y=y0;y<y1;++y)for(auto x=x0;x<x1;++x)if((x+y)%2==0)p->fillRect(QRectF(x*cell,y*cell,cell,cell),QColor(98,98,98));
    }
};
struct Rendered { quint64 generation=0,revision=0;QImage proxy,detail;QRect region;double automatic=0;bool autoRequested=false;QString error; };
}
struct PreviewDialog::State {
    PreviewDialog *owner;
    Entries entries;
    int index=-1;
    DecodeService decoder;
    quint64 generation=0,revision=0,requestId=0;
    bool requestIsRoi=false,pending=false,wantAuto=false,rendering=false;
    QRect requestedRegion;
    std::shared_ptr<FloatImage> proxy,detail;
    ImageView *view;
    ImageItem *item;
    QLabel *status,*color,*zoom;
    QPushButton *previous,*next;
    QSlider *slider;
    QDoubleSpinBox *ev;
    QComboBox *mapping;
    QTimer regionTimer;
    QFutureWatcher<Rendered> watcher;
    Cancel renderCancel;
    Qt::WindowStates previousWindowState;
    State(PreviewDialog *q,Entries values,const QString &cache):owner(q),entries(std::move(values)),decoder(cache,q) {
        q->setWindowModality(Qt::WindowModal);q->setWindowTitle("HDR Shelf · 图像预览");q->resize(1100,780);
        auto *layout=new QVBoxLayout(q);auto *nav=new QHBoxLayout;layout->addLayout(nav);
        auto button=[&](const QString &text,const char *name){auto *b=new QPushButton(text,q);b->setObjectName(name);nav->addWidget(b);return b;};
        previous=button("上一张","previewPrevious");next=button("下一张","previewNext");
        auto *fit=button("适应窗口","previewFit");auto *one=button("100%","previewActualSize");auto *full=button("全屏 F11","previewFullscreen");nav->addStretch();zoom=new QLabel(q);zoom->setObjectName("previewZoom");nav->addWidget(zoom);
        view=new ImageView(q);auto *scene=new QGraphicsScene(view);view->setScene(scene);item=new ImageItem;scene->addItem(item);layout->addWidget(view,1);
        auto *controls=new QHBoxLayout;layout->addLayout(controls);controls->addWidget(new QLabel("曝光 EV",q));
        slider=new QSlider(Qt::Horizontal,q);slider->setObjectName("previewExposureSlider");slider->setRange(-1000,1000);controls->addWidget(slider,1);
        ev=new QDoubleSpinBox(q);ev->setObjectName("previewExposure");ev->setRange(-10,10);ev->setDecimals(2);ev->setSingleStep(.1);controls->addWidget(ev);
        auto *automatic=new QPushButton("自动曝光",q);automatic->setObjectName("previewAutoExposure");controls->addWidget(automatic);
        auto *reset=new QPushButton("重置",q);reset->setObjectName("previewReset");controls->addWidget(reset);
        mapping=new QComboBox(q);mapping->setObjectName("previewToneMapping");mapping->addItems({"Reinhard","线性截断"});controls->addWidget(mapping);
        color=new QLabel(q);color->setObjectName("previewColorInfo");color->setWordWrap(true);layout->addWidget(color);
        status=new QLabel(q);status->setObjectName("previewStatus");status->setWordWrap(true);layout->addWidget(status);
        QObject::connect(previous,&QPushButton::clicked,q,[this]{owner->setCurrentIndex(index-1);});
        QObject::connect(next,&QPushButton::clicked,q,[this]{owner->setCurrentIndex(index+1);});
        QObject::connect(fit,&QPushButton::clicked,q,&PreviewDialog::fitImage);QObject::connect(one,&QPushButton::clicked,q,&PreviewDialog::actualSize);
        auto toggle=[this]{if(owner->isFullScreen())owner->setWindowState(previousWindowState);else{previousWindowState=owner->windowState();owner->showFullScreen();}};
        QObject::connect(full,&QPushButton::clicked,q,toggle);auto *shortcut=new QShortcut(QKeySequence(Qt::Key_F11),q);QObject::connect(shortcut,&QShortcut::activated,q,toggle);
        QObject::connect(slider,&QSlider::valueChanged,q,[this](int value){ev->setValue(value/100.);});
        QObject::connect(ev,&QDoubleSpinBox::valueChanged,q,[this](double value){QSignalBlocker block(slider);slider->setValue(qRound(value*100));wantAuto=false;schedule();});
        QObject::connect(mapping,&QComboBox::currentIndexChanged,q,[this]{schedule();});
        QObject::connect(reset,&QPushButton::clicked,q,[this]{wantAuto=false;ev->setValue(0);mapping->setCurrentIndex(0);schedule();});
        QObject::connect(automatic,&QPushButton::clicked,q,[this]{if(proxy){wantAuto=true;schedule();}});
        regionTimer.setSingleShot(true);regionTimer.setInterval(180);
        view->changed=[this]{zoom->setText(QString("缩放 %1%").arg(view->transform().m11()*view->devicePixelRatioF()*100,0,'f',1));regionTimer.start();};QObject::connect(&regionTimer,&QTimer::timeout,q,[this]{requestRegion();});
        QObject::connect(&decoder,&DecodeService::ready,q,[this](const DecodeResult &r){decoded(r);});
        QObject::connect(&watcher,&QFutureWatcher<Rendered>::finished,q,[this]{rendered();});
    }
    void schedule() { ++revision;if(renderCancel)renderCancel->store(true);pending=bool(proxy);startRender(); }
    void startRender() {
        if(rendering||!pending||!proxy)return;
        pending=false;rendering=true;renderCancel=std::make_shared<std::atomic_bool>(false);const auto cancel=renderCancel;
        const auto p=proxy,d=detail;const auto g=generation,v=revision;const double exposure=ev->value();const bool reinhard=mapping->currentIndex()==0,automatic=wantAuto;
        watcher.setFuture(QtConcurrent::run([p,d,g,v,exposure,reinhard,automatic,cancel]{
            Rendered result;result.generation=g;result.revision=v;result.autoRequested=automatic;
            try {double value=automatic?std::clamp(autoExposure(*p),-10.,10.):exposure;result.automatic=value;result.proxy=toneMap(*p,value,reinhard,cancel);if(d){result.detail=toneMap(*d,value,reinhard,cancel);result.region=d->region;}if(result.proxy.isNull()||(d&&result.detail.isNull()))result.error="显示图像内存不足，请缩小预览或切换图片";}
            catch(const std::exception &){result.error="显示图像内存不足，请缩小预览或切换图片";}
            return result;
        }));
    }
    void rendered() {
        auto r=watcher.result();rendering=false;
        if(r.generation==generation&&r.revision==revision) {
            if(!r.error.isEmpty()){status->setText(r.error);emit owner->previewError(r.error);}
            else {
                if(r.autoRequested){wantAuto=false;QSignalBlocker b(ev),s(slider);ev->setValue(r.automatic);slider->setValue(qRound(ev->value()*100));}
                item->proxy=std::move(r.proxy);item->detail=std::move(r.detail);item->roi=r.region;item->update();
                status->setText(QString("%1 / %2 · %3 × %4 · %5").arg(index+1).arg(entries.size()).arg(int(item->bounds.width())).arg(int(item->bounds.height())).arg(item->detail.isNull()?"全图代理预览":QString("区域预览 · 原图采样 %1%").arg(100.*item->detail.width()/std::max(1,item->roi.width()),0,'f',1)));
                emit owner->imageDisplayed(index);
            }
        }
        startRender();
    }
    void decoded(const DecodeResult &r) {
        if(index<0||r.id!=requestId||r.path!=entries[index].path||r.version!=entries[index].version)return;
        requestId=0;
        if(!r.error.isEmpty()){status->setText(r.error);emit owner->previewError(r.error);return;}
        if(!r.image)return;
        if(requestIsRoi){detail=r.image;}
        else {
            proxy=r.image;detail.reset();
            item->reset(QSize(r.metadata["width"].toInt(),r.metadata["height"].toInt()));view->setSceneRect(item->bounds);
            color->setText(r.metadata["color"].toString()+"；曝光调整仅影响显示，透明区域使用棋盘格。");
            view->fit();
        }
        schedule();regionTimer.start();
    }
    void requestRegion() {
        if(!proxy||index<0)return;
        const double proxyScale=double(proxy->width)/std::max(1.,item->bounds.width());
        if(view->transform().m11()*view->devicePixelRatioF()<=proxyScale*1.1){
            if(requestId&&requestIsRoi){decoder.cancelPreview();requestId=0;}
            if(detail){detail.reset();schedule();}return;
        }
        auto visible=view->mapToScene(view->viewport()->rect()).boundingRect().toAlignedRect().intersected(item->bounds.toRect());
        if(visible.isEmpty())return;
        // A small border avoids a new decode for each tiny movement. Each result is still bounded to 1536 pixels.
        const int dx=std::max(1,visible.width()/10),dy=std::max(1,visible.height()/10);
        auto region=visible.adjusted(-dx,-dy,dx,dy).intersected(item->bounds.toRect());
        if(detail&&(detail->region==region||(detail->region.contains(visible)&&double(detail->width)/detail->region.width()>=std::min(1.,view->transform().m11()*view->devicePixelRatioF())*.85))) {
            if(requestId&&requestIsRoi){decoder.cancelPreview();requestId=0;}
            return;
        }
        if(requestId&&requestIsRoi&&requestedRegion==region)return;
        requestIsRoi=true;requestedRegion=region;requestId=decoder.request(entries[index],true,region);
    }
};
PreviewDialog::PreviewDialog(Entries entries,int current,const QString &cache,QWidget *parent):QDialog(parent),d(std::make_unique<State>(this,std::move(entries),cache)) {setCurrentIndex(current);}
PreviewDialog::~PreviewDialog(){d->regionTimer.stop();if(d->renderCancel)d->renderCancel->store(true);d->view->changed={};d->decoder.cancelAll();d->watcher.disconnect(this);d->watcher.waitForFinished();}
int PreviewDialog::currentIndex() const{return d->index;}
double PreviewDialog::zoomScale() const{return d->view->transform().m11();}
QRect PreviewDialog::displayedRegion() const{return d->item->roi;}
bool PreviewDialog::renderBusy() const{return d->rendering||d->pending||d->requestId!=0;}
void PreviewDialog::setCurrentIndex(int index){
    if(index<0||index>=d->entries.size())return;
    ++d->generation;++d->revision;if(d->renderCancel)d->renderCancel->store(true);d->index=index;d->pending=false;d->wantAuto=false;d->regionTimer.stop();d->decoder.cancelPreview();d->requestId=0;
    d->proxy.reset();d->detail.reset();d->item->reset({});d->view->setSceneRect({});d->view->resetTransform();
    {QSignalBlocker b(d->ev),s(d->slider),m(d->mapping);d->ev->setValue(0);d->slider->setValue(0);d->mapping->setCurrentIndex(0);}
    d->previous->setEnabled(index>0);d->next->setEnabled(index+1<d->entries.size());
    setWindowTitle("HDR Shelf · "+QFileInfo(d->entries[index].path).fileName());d->color->clear();d->status->setText("正在读取全图代理预览…");
    const auto &entry=d->entries[index];
    QImage thumbnail(d->decoder.thumbnailPath(entry));
    if(!thumbnail.isNull()) {
        d->item->reset(entry.width>0&&entry.height>0?QSize(entry.width,entry.height):thumbnail.size());
        d->item->proxy=std::move(thumbnail);d->view->setSceneRect(d->item->bounds);d->view->fit();d->item->update();
        d->status->setText("已显示缓存缩略图，正在读取浮点预览…");
    }
    d->requestIsRoi=false;d->requestId=d->decoder.request(d->entries[index],true);
}
void PreviewDialog::fitImage(){d->view->fit();}
void PreviewDialog::actualSize(){d->view->one();}
void PreviewDialog::reject(){if(isFullScreen()){setWindowState(d->previousWindowState);return;}QDialog::reject();}
}
