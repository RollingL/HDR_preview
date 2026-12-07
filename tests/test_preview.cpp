#include "preview.h"
#include "worker.h"
#include "theme.h"
#include "gpu_view.h"
#include <QtTest>
#include <QApplication>
#include <QTemporaryDir>
#include <QGraphicsView>
#include <QDoubleSpinBox>
#include <QLineEdit>
#include <QSlider>
#include <QComboBox>
#include <QPushButton>
#include <QSettings>
#include <QStandardItemModel>
#include <QWheelEvent>
#include <QMouseEvent>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonDocument>
#include <QThread>
#include <cmath>
#include <OpenImageIO/imageio.h>
using namespace hdr;
class PreviewTests final:public QObject {
    Q_OBJECT
    QTemporaryDir temp;
    Entry fixture(const QString &name,int width=2048,int height=1024,float value=.5f,float alpha=1.f,int pattern=-1,int shift=0) {
        Entry e;e.path=temp.filePath(name);e.format="exr";e.width=width;e.height=height;e.status="ready";
        auto output=OIIO::ImageOutput::create(e.path.toUtf8().toStdString());if(!output)return {};
        OIIO::ImageSpec spec(width,height,4,OIIO::TypeDesc::HALF);spec.tile_width=64;spec.tile_height=64;
        QVector<float> pixels(width*height*4);for(int i=0;i<pixels.size();i+=4){pixels[i]=pixels[i+1]=pixels[i+2]=value;pixels[i+3]=alpha;}
        if(name=="panorama.exr")for(int y=0;y<height;++y)for(int x=0;x<width;++x){const auto i=(y*width+x)*4;pixels[i]=float(.4+.3*std::cos(x*6.28318530718/width));pixels[i+1]=float(.2+.6*y/height);pixels[i+2]=.6f;if(x%64<2||y%64<2)pixels[i]=pixels[i+1]=pixels[i+2]=1.5f;}
        if(pattern>=0)for(int y=0;y<height;++y)for(int x=0;x<width;++x){
            const int coordinate=pattern==1?y:pattern==2?x+y:x;
            const qsizetype i=(qsizetype(y)*width+x)*4;
            const bool odd=(coordinate+shift)%2!=0;
            if(pattern==4){
                pixels[i]=pixels[i+1]=0;
                pixels[i+2]=odd?6.f:0.f;
                pixels[i+3]=odd?.75f:.25f;
            }else{
                const float luminance=pattern==3?(odd?8.f:0.f):(odd?.01f:1.f);
                pixels[i]=pixels[i+1]=pixels[i+2]=luminance;
            }
        }
        if(!output->open(e.path.toUtf8().toStdString(),spec)||!output->write_image(OIIO::TypeDesc::FLOAT,pixels.data())||!output->close())return {};
        e.version=fileVersion(e.path);return e;
    }
private slots:
    void initTestCase(){qRegisterMetaType<DecodeResult>();}
    void gpuSingleTextureRendering(){
        if(QApplication::platformName()=="offscreen"||QApplication::platformName()=="minimal")QSKIP("GPU pixel regression requires a native window system");
        GpuImageView view;view.resize(400,200);QSignalSpy errors(&view,&GpuImageView::failed),frames(&view,&GpuImageView::presented);
        auto image=std::make_shared<FloatImage>();image->width=64;image->height=32;image->pixels.resize(64*32*4);
        for(qsizetype i=0;i<image->pixels.size();i+=4){image->pixels[i]=image->pixels[i+1]=image->pixels[i+2]=.5f;image->pixels[i+3]=1.f;}
        view.setImage(image);view.show();QTRY_VERIFY_WITH_TIMEOUT(!frames.isEmpty()||!errors.isEmpty(),10000);QVERIFY2(errors.isEmpty(),errors.isEmpty()?"":qPrintable(errors[0][0].toString()));
        const auto center=[&]{auto rendered=view.grabFramebuffer();return rendered.pixelColor(rendered.width()/2,rendered.height()/2).red();};
        QTRY_VERIFY(center()>=155&&center()<=157);
        view.setDisplay(2,true);QTRY_VERIFY(center()>=212&&center()<=214);
        view.setDisplay(2,false);QTRY_COMPARE(center(),255);
        view.setDisplay(0,true);for(qsizetype i=3;i<image->pixels.size();i+=4)image->pixels[i]=.5f;view.setImage(image);
        QTRY_VERIFY((center()>=109&&center()<=113)||(center()>=125&&center()<=129));
        const auto fullScale=view.zoomScale();view.one();QVERIFY(view.zoomScale()<fullScale);view.fit();QCOMPARE(view.zoomScale(),fullScale);
        QCOMPARE(view.textureUploads(),quint64(2));const auto uploads=view.textureUploads();
        const QPointF anchor(240,110);QWheelEvent wheel(anchor,QPointF(view.mapToGlobal(anchor.toPoint())),QPoint(),QPoint(0,120),Qt::NoButton,Qt::NoModifier,Qt::NoScrollPhase,false);QApplication::sendEvent(&view,&wheel);
        QTest::mousePress(&view,Qt::LeftButton,Qt::NoModifier,QPoint(200,100));QMouseEvent move(QEvent::MouseMove,QPointF(220,110),QPointF(view.mapToGlobal(QPoint(220,110))),Qt::NoButton,Qt::LeftButton,Qt::NoModifier);QApplication::sendEvent(&view,&move);QTest::mouseRelease(&view,Qt::LeftButton,Qt::NoModifier,QPoint(220,110));view.grabFramebuffer();QCOMPARE(view.textureUploads(),uploads);
        // Transparent black neighboring an opaque bright pixel must not darken its color during interpolation.
        auto edge=std::make_shared<FloatImage>();edge->width=2;edge->height=1;edge->pixels={.5f,.5f,.5f,1.f,0,0,0,0};view.setImage(edge);view.setDisplay(0,true);
        QTRY_VERIFY_WITH_TIMEOUT(!view.renderBusy(),10000);
        const auto rendered=view.grabFramebuffer();const int red=rendered.pixelColor(rendered.width()/2,rendered.height()/2).red();QVERIFY2((red>=109&&red<=113)||(red>=125&&red<=129),qPrintable(QString("Transparent edge red: %1").arg(red)));
        // Beyond a single GPU texture; the center lies exactly across a 2048-pixel tile seam.
        auto wide=std::make_shared<FloatImage>();wide->width=32768;wide->height=2;wide->pixels.resize(qsizetype(wide->width)*2*4);
        for(qsizetype i=0;i<wide->pixels.size();i+=4){wide->pixels[i]=wide->pixels[i+1]=wide->pixels[i+2]=.5f;wide->pixels[i+3]=1.f;}
        const auto beforeWide=view.textureUploads();view.setImage(wide);view.one();view.setDisplay(0,true);
        QTRY_VERIFY(center()>=155&&center()<=157);QCOMPARE(view.textureUploads(),beforeWide+1);QVERIFY(errors.isEmpty());
        // Left tile ends opaque, right tile starts transparent. At the seam alpha is interpolated once.
        for(int y=0;y<2;++y)for(int x=16384;x<32768;++x){const qsizetype i=(qsizetype(y)*32768+x)*4;wide->pixels[i]=wide->pixels[i+1]=wide->pixels[i+2]=wide->pixels[i+3]=0;}
        const int framesBeforeSeam=frames.size();view.setImage(wide);view.one();
        QTRY_VERIFY_WITH_TIMEOUT(frames.size()>framesBeforeSeam&&!view.renderBusy(),10000);
        const QPoint startSeam(view.width()/2,view.height()/2);QTest::mousePress(&view,Qt::LeftButton,Qt::NoModifier,startSeam);
        const QPointF endSeam=QPointF(startSeam)+QPointF(.5/view.devicePixelRatioF(),0);
        QMouseEvent seamMove(QEvent::MouseMove,endSeam,QPointF(view.mapToGlobal(startSeam)),Qt::NoButton,Qt::LeftButton,Qt::NoModifier);QApplication::sendEvent(&view,&seamMove);QTest::mouseRelease(&view,Qt::LeftButton,Qt::NoModifier,startSeam);
        const int seamRed=center();
        QVERIFY2((seamRed>=109&&seamRed<=113)||(seamRed>=125&&seamRed<=129),qPrintable(QString("Tile seam red: %1").arg(seamRed)));
        auto oversized=std::make_shared<FloatImage>();oversized->width=100000;oversized->height=1;view.setImage(oversized);
        QTRY_VERIFY_WITH_TIMEOUT(!errors.isEmpty(),5000);QVERIFY(errors[0][0].toString().contains("纹理上限"));
    }
    void panoramaModeAvailabilityAndSwitch(){
        const auto e=fixture("panorama.exr",512,256);
        PreviewDialog dialog({e},0,temp.filePath("cache"));QSignalSpy shown(&dialog,&PreviewDialog::imageDisplayed);dialog.show();
        QTRY_VERIFY_WITH_TIMEOUT(!shown.isEmpty(),15000);
        auto *twoD=dialog.findChild<QPushButton*>("previewMode2DButton");auto *panorama=dialog.findChild<QPushButton*>("previewModePanoramaButton");QVERIFY(twoD&&panorama);
        auto *gpu=dialog.findChild<GpuImageView*>();
        if(!gpu){QVERIFY(!panorama->isEnabled());return;}
        QVERIFY(panorama->isEnabled());dialog.actualSize();const auto scale=dialog.zoomScale();const auto uploads=gpu->textureUploads();
        QTest::mouseClick(panorama,Qt::LeftButton);QVERIFY(gpu->panorama());QVERIFY(!dialog.findChild<QPushButton*>("previewActualSize")->isEnabled());
        dialog.findChild<QDoubleSpinBox*>("previewExposure")->setValue(1.5);QCOMPARE(gpu->textureUploads(),uploads);
        dialog.fitImage();QCOMPARE(gpu->fieldOfView(),75.);
        QTest::qWait(100);if(!qEnvironmentVariableIsEmpty("HDRSHELF_PANORAMA_SCREENSHOT"))dialog.grab().save(qEnvironmentVariable("HDRSHELF_PANORAMA_SCREENSHOT"));
        QTest::mouseClick(twoD,Qt::LeftButton);QVERIFY(!gpu->panorama());QCOMPARE(dialog.zoomScale(),scale);QVERIFY(dialog.findChild<QPushButton*>("previewActualSize")->isEnabled());
        dialog.setCurrentIndex(0);QVERIFY(twoD->isChecked());QVERIFY(!panorama->isEnabled());
    }
    void fullscreenModeButtonsRemainClickable(){
        const auto image=fixture("fullscreen-modes.exr",512,256);QVERIFY(!image.version.isEmpty());
        QWidget parent;parent.resize(900,650);parent.show();
        PreviewDialog dialog({image},0,temp.filePath("cache"),&parent);dialog.show();
        QSignalSpy shown(&dialog,&PreviewDialog::imageDisplayed);QTRY_VERIFY_WITH_TIMEOUT(!shown.isEmpty()&&!dialog.renderBusy(),20000);
        auto *twoD=dialog.findChild<QPushButton*>("previewMode2DButton"),*panorama=dialog.findChild<QPushButton*>("previewModePanoramaButton");
        auto *full=dialog.findChild<QPushButton*>("previewFullscreen");auto *ev=dialog.findChild<QDoubleSpinBox*>("previewExposure");QVERIFY(twoD&&panorama&&full&&ev);
        auto *gpu=dialog.findChild<GpuImageView*>();const bool gpuActive=gpu&&gpu->isVisible();
        const auto uploads=gpuActive?gpu->textureUploads():0;ev->setValue(.75);
        for(int pass=0;pass<2;++pass){
            // Cover both the keyboard shortcut and the visible fullscreen action.
            if(pass==0){dialog.raise();dialog.activateWindow();QTRY_VERIFY(dialog.isActiveWindow());twoD->setFocus();QTest::keyClick(twoD,Qt::Key_F11);}else QTest::mouseClick(full,Qt::LeftButton);
            QTRY_VERIFY2(dialog.isFullScreen(),qPrintable(QString("Fullscreen entry pass %1").arg(pass)));QTRY_VERIFY(twoD->isVisible()&&panorama->isVisible());
            QVERIFY(dialog.rect().contains(QRect(twoD->mapTo(&dialog,QPoint()),twoD->size())));
            if(gpuActive){
                QVERIFY(panorama->isEnabled());QTest::mouseClick(panorama,Qt::LeftButton);QTRY_VERIFY(gpu->panorama());QVERIFY(panorama->isChecked());QVERIFY(!twoD->isChecked());
                QVERIFY(!dialog.findChild<QPushButton*>("previewActualSize")->isEnabled());
                if(pass==0&&!qEnvironmentVariableIsEmpty("HDRSHELF_FULLSCREEN_SCREENSHOT")){QTest::qWait(100);QVERIFY(dialog.grab().save(qEnvironmentVariable("HDRSHELF_FULLSCREEN_SCREENSHOT")));}
                QTest::mouseClick(twoD,Qt::LeftButton);QTRY_VERIFY(!gpu->panorama());QVERIFY(twoD->isChecked());QVERIFY(dialog.findChild<QPushButton*>("previewActualSize")->isEnabled());
                QCOMPARE(gpu->textureUploads(),uploads);
            }else{QVERIFY(!panorama->isEnabled());QTest::mouseClick(twoD,Qt::LeftButton);QVERIFY(twoD->isChecked());}
            QCOMPARE(ev->value(),.75);QVERIFY(!QApplication::activePopupWidget());
            QTest::keyClick(twoD,Qt::Key_Escape);QTRY_VERIFY(!dialog.isFullScreen());QVERIFY(dialog.isVisible());
        }
    }
    void fullImageZoomAndExposure(){
        // Keep the physical image larger than the viewport at native 100% on high DPI.
        QWidget dpiProbe;const auto dpr=dpiProbe.devicePixelRatioF();
        const auto e=fixture("large.exr",int(std::ceil(2048*dpr)),int(std::ceil(1024*dpr)));QVERIFY(!e.version.isEmpty());
        PreviewDialog dialog({e},0,temp.filePath("cache"));QSignalSpy shown(&dialog,&PreviewDialog::imageDisplayed);QSignalSpy errors(&dialog,&PreviewDialog::previewError);dialog.show();
        QTRY_VERIFY_WITH_TIMEOUT(!shown.isEmpty(),20000);QVERIFY(errors.isEmpty());
        dialog.actualSize();QTRY_VERIFY_WITH_TIMEOUT(dialog.displayedRegion()==QRect(0,0,e.width,e.height),15000);
        QVERIFY(dialog.zoomScale()>0);
        QVERIFY(!dialog.findChild<QPushButton*>("previewPrevious"));
        QVERIFY(!dialog.findChild<QPushButton*>("previewNext"));
        QTRY_VERIFY_WITH_TIMEOUT(!dialog.renderBusy(),20000);
        const int framesBefore=shown.size();
        auto *view=dialog.findChild<QGraphicsView*>("previewView");QVERIFY(view);
        auto *gpu=dialog.findChild<GpuImageView*>();if(gpu&&!gpu->isVisible())gpu=nullptr;
        QWidget *surface=gpu?static_cast<QWidget*>(gpu):view->viewport();
        QVERIFY(surface->isVisible());
        const auto imagePoint=[&](const QPoint &point){return gpu?gpu->imagePointAt(point):view->mapToScene(point);};
        const auto uploadsBefore=gpu?gpu->textureUploads():0;
        const QPoint anchor=surface->rect().center()+QPoint(45,25);const auto before=imagePoint(anchor);
        const double scaleBefore=dialog.zoomScale();
        QWheelEvent wheel(QPointF(anchor),QPointF(surface->mapToGlobal(anchor)),QPoint(),QPoint(0,120),Qt::NoButton,Qt::NoModifier,Qt::NoScrollPhase,false);
        QApplication::sendEvent(surface,&wheel);const auto after=imagePoint(anchor);
        QVERIFY(dialog.zoomScale()>scaleBefore);
        QVERIFY2(QLineF(before,after).length()<4,"Zoom should retain the cursor anchor away from view boundaries");
        const QPoint start=surface->rect().center(),end=start+QPoint(60,30);
        const auto sceneBefore=imagePoint(start);
        QTest::mousePress(surface,Qt::LeftButton,Qt::NoModifier,start);
        QMouseEvent move(QEvent::MouseMove,QPointF(end),QPointF(surface->mapToGlobal(end)),Qt::NoButton,Qt::LeftButton,Qt::NoModifier);
        QApplication::sendEvent(surface,&move);QTest::mouseRelease(surface,Qt::LeftButton,Qt::NoModifier,end);
        QVERIFY(QLineF(sceneBefore,imagePoint(start)).length()>15);
        dialog.fitImage();QTest::qWait(300);QVERIFY(!dialog.renderBusy());
        // GPU repaint presents frames; neither renderer may decode/upload again for navigation.
        if(gpu)QCOMPARE(gpu->textureUploads(),uploadsBefore);else QCOMPARE(shown.size(),framesBefore);
        QCOMPARE(dialog.displayedRegion(),QRect(0,0,e.width,e.height));
        auto *ev=dialog.findChild<QDoubleSpinBox*>("previewExposure");auto *slider=dialog.findChild<QSlider*>("previewExposureSlider");auto *mapping=dialog.findChild<QComboBox*>("previewToneMapping");
        QVERIFY(ev&&slider&&mapping);
        QCOMPARE(ev->buttonSymbols(),QAbstractSpinBox::NoButtons);
        QVERIFY(!ev->isReadOnly());
        auto *numericEditor=ev->findChild<QLineEdit*>();QVERIFY(numericEditor);
        numericEditor->setFocus();numericEditor->selectAll();
        QTest::keyClicks(numericEditor,ev->locale().toString(1.25,'f',2));QTest::keyClick(numericEditor,Qt::Key_Return);
        QCOMPARE(ev->value(),1.25);QCOMPARE(slider->value(),125);
        slider->setValue(-75);QCOMPARE(ev->value(),-.75);
        QElapsedTimer feedback;feedback.start();
        ev->setValue(8);ev->setValue(-8);ev->setValue(2);
        QTRY_VERIFY_WITH_TIMEOUT(!dialog.renderBusy(),15000);QCOMPARE(slider->value(),200);
        const auto centerColor=[&]{const auto image=gpu?gpu->grabFramebuffer():view->viewport()->grab().toImage();return image.pixelColor(image.width()/2,image.height()/2);};
        QTRY_VERIFY_WITH_TIMEOUT(centerColor().red()>=210&&centerColor().red()<=215,10000);
        qInfo()<<"Full original latest-exposure UI feedback ms:"<<feedback.elapsed();
        mapping->setCurrentIndex(1);QTRY_VERIFY_WITH_TIMEOUT(!dialog.renderBusy(),15000);QTRY_COMPARE(centerColor().red(),255);
        QVERIFY(!dialog.findChild<QPushButton*>("previewReset"));
        mapping->setCurrentIndex(0);ev->setValue(.7);
        auto *automatic=dialog.findChild<QPushButton*>("previewAutoExposure");QVERIFY(automatic);automatic->click();
        QVERIFY(automatic->isCheckable());QVERIFY(automatic->isChecked());
        QTRY_VERIFY_WITH_TIMEOUT(!dialog.renderBusy(),15000);QVERIFY(std::abs(ev->value()+1.47)<.03);
        mapping->setCurrentIndex(1);QTRY_VERIFY_WITH_TIMEOUT(!dialog.renderBusy(),15000);QVERIFY(automatic->isChecked());
        automatic->click();QTRY_VERIFY_WITH_TIMEOUT(!dialog.renderBusy(),15000);QCOMPARE(ev->value(),.7);QVERIFY(!automatic->isChecked());
        automatic->click();automatic->click();QTRY_VERIFY_WITH_TIMEOUT(!dialog.renderBusy(),15000);QCOMPARE(ev->value(),.7);
        automatic->click();ev->setValue(1.2);QTRY_VERIFY_WITH_TIMEOUT(!dialog.renderBusy(),15000);QVERIFY(!automatic->isChecked());QCOMPARE(ev->value(),1.2);
        automatic->click();QTRY_VERIFY_WITH_TIMEOUT(!dialog.renderBusy(),15000);automatic->click();QCOMPARE(ev->value(),1.2);
        auto *full=dialog.findChild<QPushButton*>("previewFullscreen");QVERIFY(full);full->click();QTRY_VERIFY(dialog.isFullScreen());QTest::keyClick(&dialog,Qt::Key_Escape);QTRY_VERIFY(!dialog.isFullScreen());QVERIFY(dialog.isVisible());
        ev->setValue(0);mapping->setCurrentIndex(0);QTRY_VERIFY_WITH_TIMEOUT(!dialog.renderBusy(),15000);
        if(!qEnvironmentVariableIsEmpty("HDRSHELF_PREVIEW_SCREENSHOT"))dialog.grab().save(qEnvironmentVariable("HDRSHELF_PREVIEW_SCREENSHOT"));
    }
    void automaticExposureDuringLoadAndSwitch(){
        const auto first=fixture("slow-preview.exr",64,32,.5f),second=fixture("auto-second.exr",64,32,.1f);
        PreviewDialog dialog({first,second},0,temp.filePath("cache"));dialog.show();
        auto *automatic=dialog.findChild<QPushButton*>("previewAutoExposure");
        auto *ev=dialog.findChild<QDoubleSpinBox*>("previewExposure");
        auto *slider=dialog.findChild<QSlider*>("previewExposureSlider");
        ev->setValue(.8);automatic->click();
        QTRY_VERIFY_WITH_TIMEOUT(!dialog.renderBusy(),15000);QVERIFY(automatic->isChecked());QVERIFY(std::abs(ev->value()+1.47)<.03);
        slider->setValue(125);QTRY_VERIFY_WITH_TIMEOUT(!dialog.renderBusy(),15000);QVERIFY(!automatic->isChecked());QCOMPARE(ev->value(),1.25);
        automatic->click();dialog.setCurrentIndex(1);
        QTRY_VERIFY_WITH_TIMEOUT(!dialog.renderBusy(),15000);QVERIFY(!automatic->isChecked());QCOMPARE(ev->value(),0.);
    }
    void automaticExposureRejectsPeriodicStrideAliasing_data(){
        QTest::addColumn<int>("width");QTest::addColumn<int>("height");QTest::addColumn<int>("pattern");
        QTest::newRow("vertical-original-report")<<1024<<512<<0;
        QTest::newRow("horizontal")<<1024<<512<<1;
        QTest::newRow("checkerboard")<<1024<<512<<2;
        QTest::newRow("larger-vertical")<<2048<<1024<<0;
        QTest::newRow("exact-small")<<256<<128<<0;
    }
    void automaticExposureRejectsPeriodicStrideAliasing(){
        QFETCH(int,width);QFETCH(int,height);QFETCH(int,pattern);
        const auto first=fixture("periodic-original.exr",width,height,.5f,1.f,pattern,0);
        const auto shifted=fixture("periodic-shifted.exr",width,height,.5f,1.f,pattern,1);
        QVERIFY(!first.version.isEmpty());QVERIFY(!shifted.version.isEmpty());
        PreviewDialog dialog({first,shifted},0,temp.filePath("cache"));dialog.show();
        auto *automatic=dialog.findChild<QPushButton*>("previewAutoExposure");auto *ev=dialog.findChild<QDoubleSpinBox*>("previewExposure");
        QVERIFY(automatic&&ev);
        const double expected=std::log2(.18/std::sqrt(.01));double values[2]{};
        for(int index=0;index<2;++index){
            if(index)dialog.setCurrentIndex(index);
            automatic->click();QTRY_VERIFY_WITH_TIMEOUT(!dialog.renderBusy(),20000);
            QVERIFY(automatic->isChecked());values[index]=ev->value();
            QVERIFY2(std::abs(values[index]-expected)<.04,qPrintable(QString("Measured %1 EV, expected approximately %2 EV").arg(values[index]).arg(expected)));
        }
        QVERIFY(std::abs(values[0]-values[1])<.06);
        // An in-flight auto result must not replace a later manual EV or new image.
        automatic->click();ev->setValue(.7);automatic->click();ev->setValue(1.25);
        QTRY_VERIFY_WITH_TIMEOUT(!dialog.renderBusy(),20000);QVERIFY(!automatic->isChecked());QCOMPARE(ev->value(),1.25);
        automatic->click();dialog.setCurrentIndex(0);
        QTRY_VERIFY_WITH_TIMEOUT(!dialog.renderBusy(),20000);QCOMPARE(ev->value(),0.);QVERIFY(!automatic->isChecked());
    }
    void transparentOriginalIsCompositedOnce(){
        const auto e=fixture("alpha.exr",2048,1024,.25f,.5f);
        PreviewDialog dialog({e},0,temp.filePath("cache"));QSignalSpy shown(&dialog,&PreviewDialog::imageDisplayed);dialog.show();
        QTRY_VERIFY_WITH_TIMEOUT(!shown.isEmpty(),20000);dialog.actualSize();
        QTRY_VERIFY_WITH_TIMEOUT(!dialog.displayedRegion().isEmpty(),15000);QTRY_VERIFY_WITH_TIMEOUT(!dialog.renderBusy(),15000);
        auto *view=dialog.findChild<QGraphicsView*>("previewView");QVERIFY(view);
        auto *gpu=dialog.findChild<GpuImageView*>();if(gpu&&!gpu->isVisible())gpu=nullptr;
        const auto image=gpu?gpu->grabFramebuffer():view->viewport()->grab().toImage();const int red=image.pixelColor(image.width()/2,image.height()/2).red();
        // sRGB(toneMap(.5)) ~=156 at alpha .5 over checker 66 or 98.
        QVERIFY2((red>=109&&red<=113)||(red>=125&&red<=129),qPrintable(QString("Unexpected alpha composite: %1").arg(red)));
    }
    void cpuMinificationFiltersHdrBeforeToneMapping(){
        QWidget dpiProbe;const auto dpr=dpiProbe.devicePixelRatioF();
        const auto stripes=fixture("hdr-stripes.exr",qRound(1024*dpr),qRound(512*dpr),0,1,3);
        const auto alpha=fixture("hdr-stripes-alpha.exr",2*qRound(992*dpr),257,0,1,4);
        QVERIFY(!stripes.version.isEmpty()&&!alpha.version.isEmpty());
        PreviewDialog dialog({stripes,alpha},0,temp.filePath("cache"));
        dialog.setFixedSize(1024,790);
        QSignalSpy shown(&dialog,&PreviewDialog::imageDisplayed),errors(&dialog,&PreviewDialog::previewError);
        dialog.show();
        QTRY_VERIFY_WITH_TIMEOUT((!shown.isEmpty()&&!dialog.renderBusy())||!errors.isEmpty(),20000);
        QVERIFY(errors.isEmpty());
        auto *view=dialog.findChild<QGraphicsView*>("previewView");QVERIFY(view);
        if(auto *gpu=dialog.findChild<GpuImageView*>();gpu&&gpu->isVisible()){
            emit gpu->failed("CPU filter test");
            QTRY_VERIFY_WITH_TIMEOUT(view->isVisible()&&!dialog.renderBusy(),20000);
        }
        QVERIFY(view->isVisible());
        const auto frame=view->viewport()->grab().toImage();
        const auto inverse=view->viewportTransform().inverted();
        const auto actualDpr=view->viewport()->devicePixelRatioF();
        const double scale=dialog.zoomScale()*actualDpr;
        QVERIFY(scale>.9&&scale<1.);
        const auto display=[](double linear){return qRound(255.*(1.055*std::pow(linear/(1.+linear),1./2.4)-.055));};
        for(int x=frame.width()/2-24;x<frame.width()/2+24;++x){
            const double sample=inverse.map(QPointF((x+.5)/actualDpr,0)).x()-.5;
            const int first=int(std::floor(sample));
            const double weight=sample-first;
            const double linear=(first%2?1.-weight:weight)*8.;
            const int expected=display(std::lerp(linear,4.,std::log2(1./scale)));
            const int actual=frame.pixelColor(x,frame.height()/2).red();
            QVERIFY2(std::abs(actual-expected)<=2,qPrintable(QString("pixel %1: %2 != %3").arg(x).arg(actual).arg(expected)));
        }
        dialog.actualSize();
        QTRY_VERIFY_WITH_TIMEOUT(!dialog.renderBusy(),10000);
        const auto full=view->viewport()->grab().toImage();
        const int x=full.width()/2,y=full.height()/2;
        const int first=full.pixelColor(x,y).red(),second=full.pixelColor(x+1,y).red();
        QCOMPARE(std::min(first,second),0);
        QCOMPARE(std::max(first,second),display(8.));

        shown.clear();
        dialog.setCurrentIndex(1);
        QTRY_VERIFY_WITH_TIMEOUT(!dialog.renderBusy()&&!shown.isEmpty(),20000);
        QCOMPARE(dialog.displayedRegion(),QRect(0,0,alpha.width,alpha.height));
        const auto blended=view->viewport()->grab().toImage();
        const auto color=blended.pixelColor(blended.width()/2,blended.height()/2);
        // The half-resolution texel has alpha .5 and straight blue 6.0.
        QVERIFY(std::abs((color.blue()-color.red())-qRound(display(6.)*.5))<=3);
        QCOMPARE(color.red(),color.green());
    }
    void staleDecodeCannotReplaceNewImage(){
        const auto slow=fixture("slow-preview.exr",512,256,.1f),fast=fixture("fast-preview.exr",512,256,.8f);
        QVERIFY(!slow.version.isEmpty());QVERIFY(!fast.version.isEmpty());
        PreviewDialog dialog({slow,fast},0,temp.filePath("cache"));QSignalSpy shown(&dialog,&PreviewDialog::imageDisplayed);dialog.show();
        QTest::qWait(100);dialog.setCurrentIndex(1);
        QTRY_VERIFY_WITH_TIMEOUT(!shown.isEmpty(),15000);QCOMPARE(dialog.currentIndex(),1);
        for(const auto &args:shown)QCOMPARE(args[0].toInt(),1);
        QTest::qWait(250);QCOMPARE(dialog.currentIndex(),1);
    }
    void errorThenNextImage(){
        Entry bad;bad.path=temp.filePath("bad.exr");QFile file(bad.path);QVERIFY(file.open(QIODevice::WriteOnly));file.write("broken");file.close();bad.version=fileVersion(bad.path);
        const auto good=fixture("recovery.exr",64,32);
        PreviewDialog dialog({bad,good},0,temp.filePath("cache"));QSignalSpy errors(&dialog,&PreviewDialog::previewError),shown(&dialog,&PreviewDialog::imageDisplayed);dialog.show();
        QTRY_VERIFY_WITH_TIMEOUT(!errors.isEmpty(),15000);dialog.setCurrentIndex(1);QTRY_VERIFY_WITH_TIMEOUT(!shown.isEmpty(),15000);QCOMPARE(dialog.currentIndex(),1);
    }
};
int main(int argc,char **argv){
    if(argc==4&&QString::fromLocal8Bit(argv[1])=="--decode"){
        QCoreApplication app(argc,argv);QFile file(app.arguments()[2]);if(!file.open(QIODevice::ReadOnly))return 2;
        auto request=QJsonDocument::fromJson(file.readAll()).object();file.close();
        if(request["path"].toString().endsWith("slow-preview.exr"))QThread::msleep(1500);
        return runWorker(app.arguments()[2],app.arguments()[3]);
    }
    configureGraphics();QApplication app(argc,argv);applyTheme(app);app.setOrganizationName("HDRShelfTests");app.setApplicationName("PreviewTests");QTemporaryDir settings;QSettings::setDefaultFormat(QSettings::IniFormat);QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,settings.path());
    PreviewTests tests;return QTest::qExec(&tests,argc,argv);
}
#include "test_preview.moc"
