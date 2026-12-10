#include "gpu_view.h"
#include "panorama_math.h"
#include <QApplication>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QSurfaceFormat>
#include <QtTest>
#include <cmath>
using namespace hdr;
namespace {
void drag(GpuImageView &view,QPointF delta) {
    const QPointF start(view.width()/2.,view.height()/2.),end=start+delta;
    QMouseEvent press(QEvent::MouseButtonPress,start,start,Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
    QMouseEvent move(QEvent::MouseMove,end,end,Qt::NoButton,Qt::LeftButton,Qt::NoModifier);
    QMouseEvent release(QEvent::MouseButtonRelease,end,end,Qt::LeftButton,Qt::NoButton,Qt::NoModifier);
    QApplication::sendEvent(&view,&press);QApplication::sendEvent(&view,&move);QApplication::sendEvent(&view,&release);
}
void wheel(GpuImageView &view,int delta) {
    QWheelEvent event(QPointF(200,100),QPointF(200,100),QPoint(),QPoint(0,delta),Qt::NoButton,Qt::NoModifier,Qt::NoScrollPhase,false);
    QApplication::sendEvent(&view,&event);
}
int display(double linear,double exposure=0) {
    const double scaled=linear*std::exp2(exposure),mapped=scaled/(1.+scaled);
    return qRound(255.*(mapped<=.0031308?12.92*mapped:1.055*std::pow(mapped,1./2.4)-.055));
}
}
class PanoramaTests final:public QObject {
    Q_OBJECT
private slots:
    void directionsAndLimits() {
        const auto at=[](double yaw,double pitch){return panorama::uv(0,0,2,yaw,pitch,75);};
        QCOMPARE(at(0,0),QPointF(.5,.5));QCOMPARE(at(90,0),QPointF(.75,.5));QCOMPARE(at(-90,0),QPointF(.25,.5));
        QVERIFY(std::abs(at(180,0).x())<1e-10);QVERIFY(at(0,90).y()<1e-10);QVERIFY(std::abs(at(0,-90).y()-1)<1e-10);
        const auto left=at(179.99,0),right=at(-179.99,0);QVERIFY(left.x()>.999);QVERIFY(right.x()<.001);
        QCOMPARE(panorama::wrapYaw(1081),1.);QCOMPARE(panorama::wrapYaw(-1081),-1.);
        QCOMPARE(panorama::clampPitch(100),89.5);QCOMPARE(panorama::clampPitch(-100),-89.5);
        QCOMPARE(panorama::clampFov(2),30.);QCOMPARE(panorama::clampFov(200),110.);
        // The top ray is exactly half the vertical field of view above the equator.
        QVERIFY(std::abs(panorama::uv(0,-1,2,0,0,90).y()-.25)<1e-10);
        QVERIFY(panorama::uv(1,0,2,0,0,75).x()>panorama::uv(1,0,1,0,0,75).x());
        QVERIFY(panorama::uv(1,0,2,0,0,30).x()<panorama::uv(1,0,2,0,0,110).x());
    }
    void interactionAndModePreservation() {
        GpuImageView view;view.resize(400,200);
        auto image=std::make_shared<FloatImage>();image->width=1024;image->height=512;view.setImage(image);
        wheel(view,120);const auto scale=view.zoomScale();view.setPanorama(true);
        QVERIFY(view.panorama());QCOMPARE(view.fieldOfView(),75.);QCOMPARE(view.zoomScale(),scale);
        drag(view,QPointF(80,20));QCOMPARE(view.yawDegrees(),-30.);QCOMPARE(view.pitchDegrees(),7.5);
        wheel(view,10000);QCOMPARE(view.fieldOfView(),30.);wheel(view,-10000);QCOMPARE(view.fieldOfView(),110.);
        drag(view,QPointF(100000,100000));QVERIFY(view.yawDegrees()>=-180&&view.yawDegrees()<180);QCOMPARE(view.pitchDegrees(),89.5);
        drag(view,QPointF(0,-100000));QCOMPARE(view.pitchDegrees(),-89.5);
        view.resetPanorama();QCOMPARE(view.yawDegrees(),0.);QCOMPARE(view.pitchDegrees(),0.);QCOMPARE(view.fieldOfView(),75.);
        view.setPanorama(false);QCOMPARE(view.zoomScale(),scale);view.setPanorama(true);view.one();QCOMPARE(view.zoomScale(),scale);
    }
    void gpuMinificationAreaAndAlpha() {
        if(QApplication::platformName()=="offscreen"||QApplication::platformName()=="minimal")QSKIP("GPU minification regression requires a native window system");
        GpuImageView view;view.resize(512,256);view.show();
        QSignalSpy errors(&view,&GpuImageView::failed),frames(&view,&GpuImageView::presented);
        QVERIFY(QTest::qWaitForWindowExposed(&view));
        const auto blank=view.grabFramebuffer();
        // Exact four-source-pixels per physical screen pixel at every DPR.
        auto image=std::make_shared<FloatImage>();image->width=blank.width()*4;image->height=blank.height()*4;
        image->pixels.resize(qsizetype(image->width)*image->height*4);
        auto fill=[&](bool transparent){for(int y=0;y<image->height;++y)for(int x=0;x<image->width;++x){
            const qsizetype i=(qsizetype(y)*image->width+x)*4;const bool bright=x%4==0;
            image->pixels[i]=bright?1.f:0.f;image->pixels[i+1]=transparent&&!bright?1000.f:0.f;
            image->pixels[i+2]=0;image->pixels[i+3]=transparent?(bright?1.f:0.f):1.f;
        }};
        fill(false);view.setImage(image);
        QTRY_VERIFY_WITH_TIMEOUT(!frames.isEmpty()||!errors.isEmpty(),10000);
        QVERIFY2(errors.isEmpty(),errors.isEmpty()?"":qPrintable(errors[0][0].toString()));
        auto first=view.grabFramebuffer();const auto uploads=view.textureUploads();
        for(int y=first.height()/4;y<first.height()*3/4;y+=17)for(int x=first.width()/4;x<first.width()*3/4;x+=19)
            QVERIFY(std::abs(first.pixelColor(x,y).red()-display(.25))<=2);
        // Half a physical output pixel changes the source phase by two columns.
        drag(view,QPointF(.5/view.devicePixelRatioF(),0));auto shifted=view.grabFramebuffer();
        for(int y=first.height()/4;y<first.height()*3/4;y+=17)for(int x=first.width()/4;x<first.width()*3/4;x+=19)
            QVERIFY(std::abs(shifted.pixelColor(x,y).red()-first.pixelColor(x,y).red())<=2);
        view.one();auto full=view.grabFramebuffer();int low=255,high=0;
        for(int x=full.width()/2-8;x<full.width()/2+8;++x){const int red=full.pixelColor(x,full.height()/2).red();low=std::min(low,red);high=std::max(high,red);}
        QVERIFY(low<5);QVERIFY(high>150);QCOMPARE(view.textureUploads(),uploads);
        // Transparent bright green must contribute neither color nor fringes.
        fill(true);frames.clear();view.setImage(image);
        QTRY_VERIFY_WITH_TIMEOUT(!frames.isEmpty()||!errors.isEmpty(),10000);QVERIFY(errors.isEmpty());
        const auto alpha=view.grabFramebuffer();
        for(int y=alpha.height()/4;y<alpha.height()*3/4;y+=17)for(int x=alpha.width()/4;x<alpha.width()*3/4;x+=19){
            const int background=((x/16+y/16)%2)?66:98;const auto actual=alpha.pixelColor(x,y);
            QVERIFY(std::abs(actual.red()-qRound(.25*display(1)+.75*background))<=2);
            QVERIFY(std::abs(actual.green()-qRound(.75*background))<=2);
        }
    }
    void gpuOddTileEdgesAndPanoramaMinification() {
        if(QApplication::platformName()=="offscreen"||QApplication::platformName()=="minimal")QSKIP("GPU tile regression requires a native window system");
        GpuImageView view;view.resize(512,256);QSignalSpy errors(&view,&GpuImageView::failed),frames(&view,&GpuImageView::presented);
        auto image=std::make_shared<FloatImage>();image->width=4099;image->height=513;
        image->pixels.resize(qsizetype(image->width)*image->height*4);
        for(qsizetype i=0;i<image->pixels.size();i+=4){image->pixels[i]=.4f;image->pixels[i+1]=.4f;image->pixels[i+2]=.4f;image->pixels[i+3]=1;}
        view.setImage(image);view.show();QTRY_VERIFY_WITH_TIMEOUT(!frames.isEmpty()||!errors.isEmpty(),10000);QVERIFY(errors.isEmpty());
        const auto flat=view.grabFramebuffer();
        for(double fx:{.01,.25,.499,.501,.75,.99})QVERIFY(std::abs(flat.pixelColor(int(flat.width()*fx),flat.height()/2).red()-display(.4))<=2);
        // Near a pole and the periodic seam, odd edge padding stays neutral.
        const auto uploads=view.textureUploads();view.setPanorama(true);
        drag(view,QPointF(-180.*view.height()/75.,89.*view.height()/75.));const auto pole=view.grabFramebuffer();
        for(double fy:{.2,.5,.8})for(double fx:{.2,.5,.8})QVERIFY(std::abs(pole.pixelColor(int(pole.width()*fx),int(pole.height()*fy)).red()-display(.4))<=2);
        QCOMPARE(view.textureUploads(),uploads);QVERIFY(errors.isEmpty());
        // Extreme minification reaches the global tail beyond per-tile levels.
        // Align the subpixel image center to one physical framebuffer sample.
        view.setPanorama(false);view.fit();const QPointF middle(view.width()/2.,view.height()/2.);
        QWheelEvent farOut(middle,middle,QPoint(),QPoint(0,-100000),Qt::NoButton,Qt::NoModifier,Qt::NoScrollPhase,false);
        QApplication::sendEvent(&view,&farOut);drag(view,QPointF(.5/view.devicePixelRatioF(),.5/view.devicePixelRatioF()));
        const auto coarse=view.grabFramebuffer();QVERIFY(std::abs(coarse.pixelColor(coarse.width()/2,coarse.height()/2).red()-display(.4))<=2);
        QCOMPARE(view.textureUploads(),uploads);
        // More than 16 layer passes guarantees an unfinished chain after one
        // paint, without relying on timing or allocating a giant square image.
        auto interrupted=std::make_shared<FloatImage>();interrupted->width=10240;interrupted->height=256;
        interrupted->pixels.fill(.8f,qsizetype(interrupted->width)*interrupted->height*4);
        frames.clear();view.setImage(interrupted);view.grabFramebuffer();QVERIFY(frames.isEmpty());
        view.setImage(nullptr);view.grabFramebuffer();frames.clear();
        auto replacement=std::make_shared<FloatImage>();replacement->width=1;replacement->height=1;replacement->pixels={.2f,.2f,.2f,1};
        view.setPanorama(false);view.setImage(replacement);
        QTRY_VERIFY_WITH_TIMEOUT(!frames.isEmpty()||!errors.isEmpty(),10000);QVERIFY(errors.isEmpty());
        const auto finalFrame=view.grabFramebuffer();QVERIFY(std::abs(finalFrame.pixelColor(finalFrame.width()/2,finalFrame.height()/2).red()-display(.2))<=2);
    }
    void gpuDiscardsAnIncompleteUpload() {
        if(QApplication::platformName()=="offscreen"||QApplication::platformName()=="minimal")QSKIP("GPU upload regression requires a native window system");
        GpuImageView view;
        view.resize(512,256);
        QSignalSpy errors(&view,&GpuImageView::failed),frames(&view,&GpuImageView::presented);
        view.show();
        QVERIFY(QTest::qWaitForWindowExposed(&view));
        QVERIFY(!view.grabFramebuffer().isNull());

        auto large=std::make_shared<FloatImage>();
        large->width=4099;
        large->height=1025;
        large->pixels.fill(.8f,qsizetype(large->width)*large->height*4);
        std::weak_ptr<FloatImage> old=large;
        view.setImage(std::move(large));
        view.grabFramebuffer();
        QVERIFY(view.renderBusy());
        QVERIFY(frames.isEmpty());
        QCOMPARE(view.textureUploads(),quint64(0));

        auto replacement=std::make_shared<FloatImage>();
        replacement->width=1;
        replacement->height=1;
        replacement->pixels={.2f,.2f,.2f,1};
        view.setImage(replacement);
        QVERIFY(old.expired());
        QTRY_VERIFY_WITH_TIMEOUT(!frames.isEmpty()||!errors.isEmpty(),10000);
        QVERIFY(errors.isEmpty());
        QCOMPARE(view.textureUploads(),quint64(1));
        QVERIFY(!view.renderBusy());
        const auto final=view.grabFramebuffer();
        QVERIFY(std::abs(final.pixelColor(final.width()/2,final.height()/2).red()-display(.2))<=2);
    }
    void gpuProjectionAndNoReupload() {
        if(QApplication::platformName()=="offscreen"||QApplication::platformName()=="minimal")QSKIP("GPU projection regression requires a native window system");
        GpuImageView view;view.resize(480,240);QSignalSpy errors(&view,&GpuImageView::failed),frames(&view,&GpuImageView::presented);
        auto image=std::make_shared<FloatImage>();image->width=512;image->height=256;image->pixels.resize(512*256*4);
        for(int y=0;y<256;++y)for(int x=0;x<512;++x){const auto i=(y*512+x)*4;image->pixels[i]=float(.5+.4*std::cos(2*std::numbers::pi*(x+.5)/512.));image->pixels[i+1]=float((y+.5)/256.);image->pixels[i+2]=.1f;image->pixels[i+3]=1;}
        view.setImage(image);view.setPanorama(true);view.show();QTRY_VERIFY_WITH_TIMEOUT(!frames.isEmpty()||!errors.isEmpty(),10000);
        QVERIFY2(errors.isEmpty(),errors.isEmpty()?"":qPrintable(errors[0][0].toString()));
        const auto checkFrame=[&](double ev){
            const auto frame=view.grabFramebuffer();
            for(double fy:{.1,.5,.9})for(double fx:{.1,.5,.9}){
                const int x=int(frame.width()*fx),y=int(frame.height()*fy);
                const auto uv=panorama::uv(2.*(x+.5)/frame.width()-1,2.*(y+.5)/frame.height()-1,double(frame.width())/frame.height(),view.yawDegrees(),view.pitchDegrees(),view.fieldOfView());
                const auto actual=frame.pixelColor(x,y);const int red=display(.5+.4*std::cos(2*std::numbers::pi*uv.x()),ev);
                const int green=display(std::clamp(uv.y(),.5/256.,255.5/256.),ev);
                if(std::abs(actual.red()-red)>2||std::abs(actual.green()-green)>2)return false;
            }return !frame.isNull();
        };
        QVERIFY(checkFrame(0));const auto uploads=view.textureUploads();QCOMPARE(uploads,quint64(1));
        // Center on the horizontal seam, then look towards the pole. Verify all
        // samples against an independent CPU ray projection at the actual DPR.
        drag(view,QPointF(-180.*view.height()/75.,0));QVERIFY(checkFrame(0));
        drag(view,QPointF(0,85.*view.height()/75.));QVERIFY(checkFrame(0));
        wheel(view,120);view.setDisplay(2,true);QVERIFY(checkFrame(2));
        view.resize(360,300);QTest::qWait(50);QVERIFY(checkFrame(2));
        view.setPanorama(false);view.grabFramebuffer();view.setPanorama(true);view.resetPanorama();QVERIFY(checkFrame(2));
        QCOMPARE(view.textureUploads(),uploads);QVERIFY(errors.isEmpty());
        // Deliberately discontinuous seam: the exact boundary must blend the
        // last and first texels, rather than clamp either edge independently.
        auto seam=std::make_shared<FloatImage>();seam->width=2;seam->height=1;seam->pixels={0,0,0,1,1,1,1,1};
        view.setImage(seam);view.setDisplay(0,true);view.resetPanorama();
        const auto beforeSeam=view.grabFramebuffer();const int cx=beforeSeam.width()/2,cy=beforeSeam.height()/2;
        const double ndcX=2.*(cx+.5)/beforeSeam.width()-1.;
        const double offset=std::atan(ndcX*double(beforeSeam.width())/beforeSeam.height()*std::tan(75.*std::numbers::pi/360.))*180./std::numbers::pi;
        drag(view,QPointF(-(180.-offset)*view.height()/75.,0));
        const auto seamFrame=view.grabFramebuffer();QVERIFY(std::abs(seamFrame.pixelColor(cx,cy).red()-display(.5))<=2);
    }
};
int main(int argc,char **argv){QSurfaceFormat format;format.setVersion(3,3);format.setProfile(QSurfaceFormat::CoreProfile);QSurfaceFormat::setDefaultFormat(format);QApplication app(argc,argv);PanoramaTests tests;return QTest::qExec(&tests,argc,argv);}
#include "test_panorama.moc"
