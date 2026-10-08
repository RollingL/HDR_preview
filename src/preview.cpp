#include "preview.h"
#include "decode.h"
#include "gpu_view.h"
#include "ui_icons.h"
#include <QFrame>
#include <QStackedWidget>
#include <QApplication>
#include <QOpenGLContext>
#include <QOffscreenSurface>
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
#include <QButtonGroup>
#include <cmath>
#include <algorithm>
#include <exception>
#include <functional>
namespace hdr {
namespace {
class ImageItem final : public QGraphicsItem {
public:
    QRectF bounds;
    QImage image;
    QRectF boundingRect() const override { return bounds; }
    void reset(const QSize &size) { prepareGeometryChange(); bounds=QRectF(QPointF(),size); image={}; update(); }
    void paint(QPainter *p,const QStyleOptionGraphicsItem*,QWidget*) override {
        p->setRenderHint(QPainter::SmoothPixmapTransform,true);
        if(!image.isNull())p->drawImage(bounds,image);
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
struct Rendered { quint64 generation=0,revision=0;QImage image;double automatic=0;bool autoRequested=false;QString error; };
}
struct PreviewDialog::State {
    PreviewDialog *owner;
    Entries entries;
    int index=-1;
    DecodeService decoder;
    quint64 generation=0,revision=0,requestId=0;
    bool pending=false,wantAuto=false,rendering=false;
    std::shared_ptr<FloatImage> original;
    QStackedWidget *stack;
    GpuImageView *gpu=nullptr;
    bool gpuActive=false;
    QString renderer="CPU 全分辨率";
    ImageView *view;
    ImageItem *item;
    QLabel *status,*color,*zoom;
    QSlider *slider;
    QDoubleSpinBox *ev;
    QComboBox *mapping;
    QWidget *mode;QButtonGroup *modes;
    QPushButton *fitButton,*oneButton,*automatic;
    double manualExposure=0;
    QFutureWatcher<Rendered> watcher;
    Cancel renderCancel;
    Qt::WindowStates previousWindowState;
    State(PreviewDialog *q,Entries values,const QString &cache):owner(q),entries(std::move(values)),decoder(cache,q) {
        q->setWindowModality(Qt::WindowModal);q->setWindowTitle("HDR Shelf · 图像预览");q->resize(1180,820);q->setMinimumSize(720,520);
        auto *layout=new QVBoxLayout(q);layout->setContentsMargins(16,16,16,12);layout->setSpacing(10);
        auto *nav=new QHBoxLayout;nav->setSpacing(8);layout->addLayout(nav);
        auto button=[&](const QString &text,const char *name){auto *b=new QPushButton(text,q);b->setObjectName(name);nav->addWidget(b);return b;};
        // Direct controls remain in the fullscreen dialog's widget hierarchy;
        // switching modes never depends on a separate native popup window.
        mode=new QWidget(q);mode->setObjectName("previewMode");mode->setAccessibleName("预览模式");
        auto *modeLayout=new QHBoxLayout(mode);modeLayout->setContentsMargins(0,0,0,0);modeLayout->setSpacing(4);
        modes=new QButtonGroup(q);modes->setExclusive(true);
        for(int index=0;index<2;++index){auto *choice=new QPushButton(index?"360° 环视":"二维图像",mode);choice->setObjectName(index?"previewModePanoramaButton":"previewMode2DButton");choice->setCheckable(true);choice->setAutoDefault(false);modes->addButton(choice,index);modeLayout->addWidget(choice);}
        modes->button(0)->setChecked(true);nav->addWidget(mode);
        auto *fit=button("适应窗口","previewFit");fitButton=fit;auto *one=button("100%","previewActualSize");oneButton=one;auto *full=button("全屏 F11","previewFullscreen");nav->addStretch();zoom=new QLabel(q);zoom->setObjectName("previewZoom");zoom->setWordWrap(true);zoom->setAlignment(Qt::AlignRight|Qt::AlignVCenter);zoom->setProperty("role","secondary");nav->addWidget(zoom);
        fit->setIcon(ui::icon(u"scan"));full->setIcon(ui::icon(u"maximize"));
        fit->setToolTip("二维图像适应窗口；环视模式重置视角");one->setToolTip("按屏幕物理像素显示原图");
        view=new ImageView(q);view->setFrameShape(QFrame::NoFrame);auto *scene=new QGraphicsScene(view);view->setScene(scene);item=new ImageItem;scene->addItem(item);stack=new QStackedWidget(q);stack->addWidget(view);layout->addWidget(stack,1);
        // Offscreen CI and machines without a usable GL context use the complete CPU image.
        if(QApplication::platformName()!="offscreen"&&QApplication::platformName()!="minimal") {
            QOpenGLContext probe;probe.setFormat(QSurfaceFormat::defaultFormat());
            if(probe.create()) {QOffscreenSurface surface;surface.setFormat(probe.format());surface.create();
                if(probe.makeCurrent(&surface)) {const auto format=probe.format();gpuActive=format.majorVersion()>3||(format.majorVersion()==3&&format.minorVersion()>=3);probe.doneCurrent();}
            }
        }
        if(gpuActive){gpu=new GpuImageView(q);stack->addWidget(gpu);stack->setCurrentWidget(gpu);renderer="GPU 全分辨率";
            QObject::connect(gpu,&GpuImageView::failed,q,[this](const QString &reason){fallback(reason);});
            QObject::connect(gpu,&GpuImageView::changed,q,[this]{updateZoom();});
            QObject::connect(gpu,&GpuImageView::presented,q,[this]{if(original){showStatus();emit owner->imageDisplayed(index);}});
            QTimer::singleShot(1500,q,[this]{if(gpuActive&&!gpu->isValid())fallback("GPU 显示上下文不可用");});
        }
        auto *adjustments=new QFrame(q);adjustments->setObjectName("previewAdjustments");adjustments->setProperty("role","panel");
        auto *controls=new QHBoxLayout(adjustments);controls->setContentsMargins(12,10,12,10);controls->setSpacing(10);
        layout->addWidget(adjustments);controls->addWidget(new QLabel("曝光 EV",q));
        slider=new QSlider(Qt::Horizontal,q);slider->setObjectName("previewExposureSlider");slider->setRange(-1000,1000);controls->addWidget(slider,1);
        ev=new QDoubleSpinBox(q);ev->setObjectName("previewExposure");ev->setButtonSymbols(QAbstractSpinBox::NoButtons);ev->setRange(-10,10);ev->setDecimals(2);ev->setSingleStep(.1);controls->addWidget(ev);
        automatic=new QPushButton("自动曝光",q);automatic->setObjectName("previewAutoExposure");automatic->setCheckable(true);automatic->setIcon(ui::icon(u"sun"));
        automatic->setToolTip("开启时自动计算曝光；关闭恢复手动值。手动调整曝光会退出自动模式。");controls->addWidget(automatic);
        mapping=new QComboBox(q);mapping->setObjectName("previewToneMapping");mapping->addItems({"Reinhard","线性截断"});controls->addWidget(mapping);
        color=new QLabel(q);color->setObjectName("previewColorInfo");color->setWordWrap(true);color->setProperty("role","secondary");layout->addWidget(color);
        status=new QLabel(q);status->setObjectName("previewStatus");status->setWordWrap(true);status->setProperty("role","secondary");layout->addWidget(status);
        QObject::connect(fit,&QPushButton::clicked,q,&PreviewDialog::fitImage);QObject::connect(one,&QPushButton::clicked,q,&PreviewDialog::actualSize);
        auto toggle=[this]{if(owner->isFullScreen())owner->setWindowState(previousWindowState);else{previousWindowState=owner->windowState();owner->showFullScreen();}};
        QObject::connect(full,&QPushButton::clicked,q,toggle);auto *shortcut=new QShortcut(QKeySequence(Qt::Key_F11),q);QObject::connect(shortcut,&QShortcut::activated,q,toggle);
        QObject::connect(slider,&QSlider::valueChanged,q,[this](int value){ev->setValue(value/100.);});
        QObject::connect(ev,&QDoubleSpinBox::valueChanged,q,[this](double value){QSignalBlocker block(slider);slider->setValue(qRound(value*100));wantAuto=false;manualExposure=value;{QSignalBlocker autoBlock(automatic);automatic->setChecked(false);}schedule();});
        QObject::connect(mapping,&QComboBox::currentIndexChanged,q,[this]{schedule();});
        QObject::connect(automatic,&QPushButton::toggled,q,[this](bool enabled){
            if(enabled){manualExposure=ev->value();wantAuto=true;}
            else {wantAuto=false;QSignalBlocker e(ev),s(slider);ev->setValue(manualExposure);slider->setValue(qRound(ev->value()*100));}
            schedule();
        });
        QObject::connect(modes,&QButtonGroup::idClicked,q,[this](int value){setMode(value);});
        updateMode();
        view->changed=[this]{updateZoom();};
        QObject::connect(&decoder,&DecodeService::ready,q,[this](const DecodeResult &r){decoded(r);});
        QObject::connect(&watcher,&QFutureWatcher<Rendered>::finished,q,[this]{rendered();});
    }
    bool panoramaAvailable() const {return gpuActive&&original&&std::abs(qint64(original->width)-qint64(original->height)*2)<=1;}
    void setMode(int value){
        if(value==1&&!panoramaAvailable())value=0;
        modes->button(value)->setChecked(true);
        if(gpu)gpu->setPanorama(value==1);
        fitButton->setText(value==1?"重置视角":"适应窗口");oneButton->setEnabled(value==0);updateZoom();showStatus();
    }
    void updateMode(){
        modes->button(1)->setEnabled(panoramaAvailable());
        mode->setToolTip(!gpuActive?"360° 环视需要 OpenGL 3.3 GPU 显示支持；当前使用二维 CPU 预览。":"360° 环视按完整 2:1 经纬度全景解释图像；拖动环视，滚轮调整视角。立方体贴图和普通照片不适用。");
        if(!panoramaAvailable()&&modes->checkedId()!=0)setMode(0);
    }
    void updateZoom(){if(gpuActive&&gpu->panorama()){zoom->setText(QString("视角 %1°\n方位 %2° · 俯仰 %3°").arg(gpu->fieldOfView(),0,'f',0).arg(gpu->yawDegrees(),0,'f',0).arg(gpu->pitchDegrees(),0,'f',0));return;}if(zoom)zoom->setText(QString("缩放 %1%").arg(owner->zoomScale()*owner->devicePixelRatioF()*100,0,'f',1));}
    void showStatus(){
        if(!original)return;
        if(gpuActive&&gpu->renderBusy()){status->setText("原图已载入，正在准备 GPU 显示…");return;}
        QString hint;
        if(gpuActive&&gpu->panorama())hint=" · 拖动环视，滚轮调整视角；按 2:1 经纬度全景显示";
        else if(!panoramaAvailable())hint=" · 360° 环视需 GPU 和 2:1 经纬度全景";
        status->setText(QString("%1 × %2 · %3 · 原图像素已完整载入").arg(original->width).arg(original->height).arg(renderer)+hint);
    }
    void fallback(const QString &reason){if(!gpuActive)return;gpuActive=false;updateMode();renderer="CPU 全分辨率（"+reason+"）";stack->setCurrentWidget(view);gpu->setImage({});view->fit();schedule();}
    void schedule() { ++revision;if(renderCancel)renderCancel->store(true);pending=bool(original);startRender(); }
    void startRender() {
        if(rendering||!pending||!original)return;
        pending=false;
        if(gpuActive&&!wantAuto){gpu->setDisplay(ev->value(),mapping->currentIndex()==0);showStatus();return;}
        rendering=true;renderCancel=std::make_shared<std::atomic_bool>(false);const auto cancel=renderCancel;
        const auto image=original;const auto g=generation,v=revision;const double exposure=ev->value();const bool reinhard=mapping->currentIndex()==0,automatic=wantAuto,gpuOnly=gpuActive;
        watcher.setFuture(QtConcurrent::run([image,g,v,exposure,reinhard,automatic,gpuOnly,cancel]{
            Rendered result;result.generation=g;result.revision=v;result.autoRequested=automatic;
            try {
                double value=exposure;
                if(automatic){
                    // One deterministically jittered sample per 2D stratum, at most
                    // 262144 samples. A fixed linear stride aliases periodic pixels.
                    // Weight by stratum area so uneven edge cells are not overrepresented.
                    // Small images are measured exactly. No image copy or sample buffer.
                    constexpr qsizetype budget=262144;
                    const qsizetype pixels=qsizetype(image->width)*image->height;
                    double sum=0,weight=0;
                    auto accumulate=[&](qsizetype pixel,double area){
                        const float *p=image->pixels.constData()+pixel*4;
                        const double lum=.2126*std::max(0.f,p[0])+.7152*std::max(0.f,p[1])+.0722*std::max(0.f,p[2]);
                        if(p[3]>0&&std::isfinite(lum)){sum+=area*std::log(std::max(lum,1e-6));weight+=area;}
                    };
                    if(pixels<=budget){
                        for(qsizetype i=0;i<pixels;++i){if(cancel->load())return result;accumulate(i,1);}
                    }else{
                        const int columns=std::clamp(int(std::sqrt(double(budget)*image->width/image->height)),1,std::min(image->width,int(budget)));
                        const int rows=std::min(image->height,int(budget)/columns);
                        // SplitMix64 finalizer: stable, independent x/y offsets for each
                        // cell, rather than reusing one sampling phase across a whole row.
                        auto mix=[](quint64 n){n+=0x9e3779b97f4a7c15ULL;n=(n^(n>>30))*0xbf58476d1ce4e5b9ULL;n=(n^(n>>27))*0x94d049bb133111ebULL;return n^(n>>31);};
                        for(int row=0;row<rows;++row)for(int column=0;column<columns;++column){
                            if(cancel->load())return result;
                            const qsizetype x0=qsizetype(column)*image->width/columns,x1=qsizetype(column+1)*image->width/columns;
                            const qsizetype y0=qsizetype(row)*image->height/rows,y1=qsizetype(row+1)*image->height/rows;
                            const quint64 cell=quint64(row)*columns+column;
                            const qsizetype x=x0+qsizetype(mix(cell*2)%quint64(x1-x0));
                            const qsizetype y=y0+qsizetype(mix(cell*2+1)%quint64(y1-y0));
                            accumulate(y*image->width+x,double(x1-x0)*double(y1-y0));
                        }
                    }
                    value=weight?std::clamp(std::log2(.18/std::exp(sum/weight)),-10.,10.):0;
                }
                result.automatic=value;
                if(!gpuOnly){result.image=toneMap(*image,value,reinhard,cancel);if(result.image.isNull()&&!cancel->load())result.error="完整原图显示内存不足，请关闭其他大图后重试";}
            } catch(const std::exception &){result.error="完整原图显示内存不足，请关闭其他大图后重试";}
            return result;
        }));
    }
    void rendered() {
        auto r=watcher.result();rendering=false;
        if(r.generation==generation&&r.revision==revision) {
            if(!r.error.isEmpty()){status->setText(r.error);emit owner->previewError(r.error);}
            else {
                if(r.autoRequested){wantAuto=false;QSignalBlocker b(ev),s(slider);ev->setValue(r.automatic);slider->setValue(qRound(ev->value()*100));}
                if(gpuActive)gpu->setDisplay(ev->value(),mapping->currentIndex()==0);
                else if(!r.image.isNull()){item->image=std::move(r.image);item->update();}
                showStatus();if(!gpuActive)emit owner->imageDisplayed(index);
            }
        }
        startRender();
    }
    void decoded(const DecodeResult &r) {
        if(index<0||r.id!=requestId||r.path!=entries[index].path||r.version!=entries[index].version)return;
        requestId=0;
        if(!r.error.isEmpty()){status->setText("无法打开素材："+r.error);emit owner->previewError(r.error);return;}
        if(!r.image)return;
        original=r.image;
        item->reset(QSize(original->width,original->height));view->setSceneRect(item->bounds);
        color->setText(r.metadata["color"].toString()+"；曝光仅影响显示，透明区域使用棋盘格。");
        if(gpuActive)gpu->setImage(original);else view->fit();
        updateMode();schedule();
    }
};
PreviewDialog::PreviewDialog(Entries entries,int current,const QString &cache,QWidget *parent):QDialog(parent),d(std::make_unique<State>(this,std::move(entries),cache)) {setCurrentIndex(current);}
PreviewDialog::~PreviewDialog(){if(d->renderCancel)d->renderCancel->store(true);d->view->changed={};d->decoder.cancelAll();d->watcher.disconnect(this);d->watcher.waitForFinished();}
int PreviewDialog::currentIndex() const{return d->index;}
double PreviewDialog::zoomScale() const{return d->gpuActive?d->gpu->zoomScale():d->view->transform().m11();}
QRect PreviewDialog::displayedRegion() const{return d->original?QRect(0,0,d->original->width,d->original->height):QRect();}
bool PreviewDialog::renderBusy() const{return d->rendering||d->pending||d->requestId!=0||(d->gpuActive&&d->gpu->renderBusy());}
void PreviewDialog::setCurrentIndex(int index){
    if(index<0||index>=d->entries.size())return;
    ++d->generation;++d->revision;if(d->renderCancel)d->renderCancel->store(true);d->index=index;d->pending=false;d->wantAuto=false;d->decoder.cancelPreview();d->requestId=0;
    d->original.reset();d->updateMode();if(d->gpu)d->gpu->setImage({});d->item->reset({});d->view->setSceneRect({});d->view->resetTransform();
    {QSignalBlocker b(d->ev),s(d->slider),m(d->mapping);d->ev->setValue(0);d->slider->setValue(0);d->mapping->setCurrentIndex(0);QSignalBlocker a(d->automatic);d->automatic->setChecked(false);d->manualExposure=0;}
    setWindowTitle("HDR Shelf · "+QFileInfo(entryDisplayPath(d->entries[index])).fileName());d->color->clear();d->status->setText("正在完整载入原图…大图首次加载需等待，载入后缩放和平移不会重新解码。");
    d->requestId=d->decoder.requestFull(d->entries[index]);
}
void PreviewDialog::fitImage(){if(d->gpuActive&&d->gpu->panorama())d->gpu->resetPanorama();else if(d->gpuActive)d->gpu->fit();else d->view->fit();}
void PreviewDialog::actualSize(){if(d->gpuActive)d->gpu->one();else d->view->one();}
void PreviewDialog::reject(){if(isFullScreen()){setWindowState(d->previousWindowState);return;}QDialog::reject();}
}
