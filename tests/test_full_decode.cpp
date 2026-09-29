#include "decode.h"
#include "worker.h"
#include <QtTest>
#include <QTemporaryDir>
#include <OpenImageIO/imageio.h>
using namespace hdr;
class FullDecodeTests:public QObject {
    Q_OBJECT
private slots:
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
    void originalPixels_data() {
        QTest::addColumn<bool>("tiled");
        QTest::addColumn<int>("width");
        QTest::newRow("scanline")<<false<<2051;
        QTest::newRow("tiled-offset")<<true<<2051;
        QTest::newRow("32k-scanline")<<false<<32769;
        QTest::newRow("32k-tiled-offset")<<true<<32769;
    }
    void originalPixels() {
        QFETCH(bool,tiled);QFETCH(int,width);
        QTemporaryDir dir;
        const auto path=dir.filePath("original.exr");
        // Above the old 1536px preview cap, with partial edge tiles and offset window.
        constexpr int height=37;
        OIIO::ImageSpec spec(width,height,4,OIIO::TypeDesc::FLOAT);
        spec.x=-13;spec.y=21;spec.full_x=-13;spec.full_y=21;
        if(tiled) {spec.tile_width=32;spec.tile_height=16;}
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
        for(const QPoint p:{QPoint(0,0),QPoint(1537,19),QPoint(width-1,height-1)}) {
            const auto i=(p.y()*width+p.x())*4;
            QCOMPARE(result.image->pixels[i],float(p.x()));
            QCOMPARE(result.image->pixels[i+1],float(p.y()));
            QCOMPARE(result.image->pixels[i+2],.25f);QCOMPARE(result.image->pixels[i+3],.5f);
        }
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
