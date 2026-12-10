#include "decode.h"
#include "worker.h"
#include <QtTest>
#include <QTemporaryDir>
#include <QColorSpace>
#include <QColorTransform>
#include <QRgbaFloat>
#include <OpenImageIO/imageio.h>
#include <cmath>
#include <limits>
using namespace hdr;
class FullDecodeTests:public QObject {
    Q_OBJECT
private slots:
    void previewServicesDoNotStartCacheMaintenance() {
        QTemporaryDir dir;DecodeService service(dir.filePath("cache"));
        QVERIFY(service.isIdle());
        service.setCacheDirectory(dir.filePath("other/cache"));QVERIFY(service.isIdle());
    }
    void temporaryStorageFailureAndRecovery() {
        QTemporaryDir dir;
        QFile blocked(dir.filePath("blocked"));QVERIFY(blocked.open(QIODevice::WriteOnly));blocked.close();
        DecodeService service(blocked.fileName()+"/cache");QSignalSpy spy(&service,&DecodeService::ready);
        Entry entry;entry.path=blocked.fileName();entry.version=fileVersion(entry.path);
        service.requestFull(entry);QTRY_COMPARE(spy.count(),1);
        QCOMPARE(qvariant_cast<DecodeResult>(spy[0][0]).code,QString("cache_io"));QTRY_VERIFY_WITH_TIMEOUT(service.isIdle(),5000);
        service.setCacheDirectory(dir.filePath("new/cache"));QCOMPARE(service.cacheDirectory(),dir.filePath("new/cache"));
        service.requestFull(entry);QTRY_COMPARE_WITH_TIMEOUT(spy.count(),2,30000);
        QCOMPARE(qvariant_cast<DecodeResult>(spy[1][0]).code,QString("corrupt"));QTRY_VERIFY_WITH_TIMEOUT(service.isIdle(),5000);
        QVERIFY(QDir(dir.filePath("new/work")).exists());
        QCOMPARE(QDir(dir.filePath("new/work")).entryList(QDir::Dirs|QDir::NoDotAndDotDot).size(),0);
    }
    void rgbPixelsMatchGeneralAlphaPath_data(){
        QTest::addColumn<bool>("tiled");QTest::addColumn<int>("width");QTest::addColumn<int>("height");
        QTest::newRow("scanline-tail")<<false<<259<<515;
        QTest::newRow("partial-tiles")<<true<<259<<515;
        QTest::newRow("partial-width-tile-groups")<<true<<32769<<37;
    }
    void rgbPixelsMatchGeneralAlphaPath() {
        QFETCH(bool,tiled);QFETCH(int,width);QFETCH(int,height);QTemporaryDir dir;
        QVector<float> rgb(width*height*3),expected(width*height*4);
        for(int y=0;y<height;++y)for(int x=0;x<width;++x){const int i=y*width+x;rgb[i*3]=float(x%17-8);rgb[i*3+1]=float(y%31)*.25f;rgb[i*3+2]=float((x+y)%11)*10;}
        rgb[0]=std::numeric_limits<float>::quiet_NaN();rgb[((height-4)*width+width-1)*3+1]=std::numeric_limits<float>::infinity();rgb[(height*width-1)*3+2]=-std::numeric_limits<float>::infinity();
        for(int i=0;i<width*height;++i){for(int c=0;c<3;++c)expected[i*4+c]=std::isfinite(rgb[i*3+c])?rgb[i*3+c]:0.f;expected[i*4+3]=1.f;}
        DecodeService service(dir.filePath("cache"));QSignalSpy ready(&service,&DecodeService::ready);
        for(int channels:{3,4}) {
            const auto path=dir.filePath(QString("original-%1.exr").arg(channels));OIIO::ImageSpec spec(width,height,channels,OIIO::TypeDesc::FLOAT);spec.x=-13;spec.y=21;spec.full_x=-13;spec.full_y=21;
            if(tiled){spec.tile_width=64;spec.tile_height=256;}
            QVector<float> source(width*height*channels);for(int i=0;i<width*height;++i){for(int c=0;c<3;++c)source[i*channels+c]=rgb[i*3+c];if(channels==4)source[i*4+3]=1.f;}
            auto output=OIIO::ImageOutput::create(path.toStdString());QVERIFY(output);QVERIFY(output->open(path.toStdString(),spec));QVERIFY(output->write_image(OIIO::TypeDesc::FLOAT,source.constData()));QVERIFY(output->close());
            Entry entry;entry.path=path;entry.version=fileVersion(path);ready.clear();service.requestFull(entry);QTRY_COMPARE_WITH_TIMEOUT(ready.size(),1,15000);
            const auto result=qvariant_cast<DecodeResult>(ready[0][0]);QVERIFY2(result.error.isEmpty(),qPrintable(result.error));QVERIFY(result.image);QCOMPARE(result.image->region,QRect(0,0,width,height));QCOMPARE(result.image->pixels,expected);QCOMPARE(fileVersion(path),entry.version);
        }
    }
    void originalPixels_data() {
        QTest::addColumn<bool>("tiled");
        QTest::addColumn<int>("width");
        QTest::addColumn<bool>("chroma");
        QTest::newRow("scanline")<<false<<2051<<false;
        QTest::newRow("tiled-offset")<<true<<2051<<false;
        QTest::newRow("32k-scanline")<<false<<32769<<false;
        QTest::newRow("32k-tiled-offset")<<true<<32769<<false;
        QTest::newRow("scanline-chromaticities")<<false<<2051<<true;
        QTest::newRow("tiled-chromaticities")<<true<<2051<<true;
    }
    void originalPixels() {
        QFETCH(bool,tiled);QFETCH(int,width);QFETCH(bool,chroma);
        QTemporaryDir dir;
        const auto path=dir.filePath("original.exr");
        // Above the old 1536px preview cap, with partial edge tiles and offset window.
        constexpr int height=37;
        OIIO::ImageSpec spec(width,height,4,OIIO::TypeDesc::FLOAT);
        spec.x=-13;spec.y=21;spec.full_x=-13;spec.full_y=21;
        if(tiled) {spec.tile_width=32;spec.tile_height=256;}
        const float primaries[8]={.64f,.33f,.30f,.60f,.15f,.06f,.3127f,.3290f};
        if(chroma)spec.attribute("chromaticities",OIIO::TypeDesc("float[8]"),primaries);
        auto out=OIIO::ImageOutput::create(path.toStdString());QVERIFY(out);
        QVERIFY(out->open(path.toStdString(),spec));
        QVector<float> data(width*height*4);
        for(int y=0;y<height;++y) for(int x=0;x<width;++x) {
            const int i=(y*width+x)*4;
            data[i]=float(x)*.5f; data[i+1]=float(y)*.5f;data[i+2]=.125f;data[i+3]=.5f;
        }
        QVERIFY(out->write_image(OIIO::TypeDesc::FLOAT,data.constData()));QVERIFY(out->close());
        DecodeService service(dir.filePath("cache")); QSignalSpy spy(&service,&DecodeService::ready);
        Entry entry;entry.path=path;entry.version=fileVersion(path);
        const auto id=service.requestFull(entry);
        QTRY_COMPARE_WITH_TIMEOUT(spy.count(),1,30000);
        const auto result=qvariant_cast<DecodeResult>(spy[0][0]);
        QVERIFY2(result.error.isEmpty(),qPrintable(result.error));QCOMPARE(result.id,id);QVERIFY(result.preview);
        QVERIFY(result.image);QCOMPARE(result.image->width,width);QCOMPARE(result.image->height,height);
        QCOMPARE(result.image->region,QRect(0,0,width,height));
        if(!chroma)for(const QPoint p:{QPoint(0,0),QPoint(1537,19),QPoint(width-1,height-1)}) {
            const auto i=(p.y()*width+p.x())*4;
            QCOMPARE(result.image->pixels[i],float(p.x()));
            QCOMPARE(result.image->pixels[i+1],float(p.y()));
            QCOMPARE(result.image->pixels[i+2],.25f);QCOMPARE(result.image->pixels[i+3],.5f);
        }
        // Every sample must survive strip/tile transport exactly, including
        // partial-width batches and cropped edge tiles. Alpha is unassociated.
        const QColorSpace source(QPointF(primaries[6],primaries[7]),QPointF(primaries[0],primaries[1]),QPointF(primaries[2],primaries[3]),QPointF(primaries[4],primaries[5]),QColorSpace::TransferFunction::Linear);
        const auto transform=source.transformationToColorSpace(QColorSpace(QColorSpace::SRgbLinear));
        for(qsizetype i=0;i<data.size();i+=4){
            data[i]*=2;data[i+1]*=2;data[i+2]*=2;
            if(chroma){const auto converted=transform.map(QRgbaFloat32::fromRgba(data[i],data[i+1],data[i+2],data[i+3]));data[i]=converted.red();data[i+1]=converted.green();data[i+2]=converted.blue();}
        }
        QCOMPARE(result.image->pixels,data);
        // A completed watcher must remain idle; replacing its future later must not
        // deliver a duplicate result or query an empty default future.
        QTest::qWait(200);QCOMPARE(spy.count(),1);
        const auto next=service.requestFull(entry);
        QTRY_COMPARE_WITH_TIMEOUT(spy.count(),2,30000);
        QCOMPARE(qvariant_cast<DecodeResult>(spy[1][0]).id,next);
        QTest::qWait(200);QCOMPARE(spy.count(),2);
        QSignalSpy started(&service,&DecodeService::started);
        quint64 canceledId=0;
        const auto cancelConnection=connect(&service,&DecodeService::started,&service,[&](quint64 id){
            if(id==canceledId) service.cancelPreview();
        });
        canceledId=service.requestFull(entry);
        QTRY_VERIFY_WITH_TIMEOUT(!started.isEmpty(),5000);
        disconnect(cancelConnection);
        const auto afterCancel=service.requestFull(entry);
        QTRY_COMPARE_WITH_TIMEOUT(spy.count(),3,30000);
        const auto recovered=qvariant_cast<DecodeResult>(spy[2][0]);
        QCOMPARE(recovered.id,afterCancel);QVERIFY2(recovered.error.isEmpty(),qPrintable(recovered.error));
        QCOMPARE(recovered.image->width,width);
        QTest::qWait(200);QCOMPARE(spy.count(),3);
    }
};
int main(int argc,char **argv) {
    QCoreApplication app(argc,argv);
    if(app.arguments().size()==4 && app.arguments()[1]=="--decode") return runWorker(app.arguments()[2],app.arguments()[3]);
    qRegisterMetaType<DecodeResult>();
    FullDecodeTests test;return QTest::qExec(&test,argc,argv);
}
#include "test_full_decode.moc"
