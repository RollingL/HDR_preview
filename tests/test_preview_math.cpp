#include "types.h"
#include "worker.h"
#include <QtTest>
#include <QTemporaryDir>
#include <QJsonDocument>
#include <QJsonArray>
#include <QProcess>
#include <OpenImageIO/imageio.h>
#include <cstring>
#include <cmath>
using namespace hdr;
class PreviewMathTests final : public QObject {
    Q_OBJECT
private slots:
    void regionPixels_data() {
        QTest::addColumn<QRect>("region");
        QTest::newRow("non-aligned-cross-tile") << QRect(13, 7, 37, 25);
        QTest::newRow("partial-edge-tiles") << QRect(79, 48, 22, 19);
        QTest::newRow("reduced-region") << QRect(3, 2, 98, 65);
    }
    void regionPixels() {
        QFETCH(QRect, region);
        QTemporaryDir temp; QVERIFY(temp.isValid());
        QVector<float> previous;
        for (bool tiled : {false, true}) {
            const auto path = temp.filePath(tiled ? "tiled.exr" : "scanline.exr");
            OIIO::ImageSpec spec(101, 67, 3, OIIO::TypeDesc::FLOAT);
            spec.x=-11; spec.y=23; spec.full_x=-40; spec.full_y=-20;
            spec.full_width=180; spec.full_height=120;
            if(tiled) {spec.tile_width=16; spec.tile_height=16;}
            auto output=OIIO::ImageOutput::create(path.toUtf8().toStdString());
            QVERIFY(output); QVERIFY(output->open(path.toUtf8().toStdString(),spec));
            QVector<float> pixels(101*67*3);
            for(int y=0;y<67;++y) for(int x=0;x<101;++x) {
                const auto i=(y*101+x)*3;
                pixels[i]=float(x)/101; pixels[i+1]=float(y)/67; pixels[i+2]=2.f;
            }
            QVERIFY(output->write_image(OIIO::TypeDesc::FLOAT,pixels.constData())); QVERIFY(output->close());
            const auto request=temp.filePath("request.json"),response=temp.filePath("response.json");
            QFile file(request); QVERIFY(file.open(QIODevice::WriteOnly));
            file.write(QJsonDocument(QJsonObject{{"path",path},{"version",fileVersion(path)},
                {"edge",64},{"region",QJsonArray{region.x(),region.y(),region.width(),region.height()}}}).toJson());file.close();
            QProcess child;child.start(QCoreApplication::applicationFilePath(),{"--decode",request,response});
            QVERIFY(child.waitForFinished(30000));QCOMPARE(child.exitStatus(),QProcess::NormalExit);QCOMPARE(child.exitCode(),0);
            QFile result(response);QVERIFY(result.open(QIODevice::ReadOnly));
            const auto json=QJsonDocument::fromJson(result.readAll()).object();
            QVERIFY2(json["error"].toString().isEmpty(),qPrintable(json["error"].toString()));
            QCOMPARE(json["metadata"].toObject()["x"].toInt(),-11);
            const int width=json["width"].toInt(),height=json["height"].toInt();
            const double scale=std::min(1.,64./std::max(region.width(),region.height()));
            QCOMPARE(width,int(std::ceil(region.width()*scale)));QCOMPARE(height,int(std::ceil(region.height()*scale)));
            QFile raw(response+".float");QVERIFY(raw.open(QIODevice::ReadOnly));
            const auto bytes=raw.readAll();QCOMPARE(bytes.size(),qsizetype(width*height*4*sizeof(float)));
            QVector<float> decoded(width*height*4);std::memcpy(decoded.data(),bytes.constData(),size_t(bytes.size()));
            // Independent expected averages from contiguous source pixel ranges per output bin.
            for(int y=0;y<height;++y) for(int x=0;x<width;++x) {
                const int firstX=(x*region.width()+width-1)/width;
                const int lastX=((x+1)*region.width()+width-1)/width-1;
                const int firstY=(y*region.height()+height-1)/height;
                const int lastY=((y+1)*region.height()+height-1)/height-1;
                const auto i=(y*width+x)*4;
                QVERIFY(std::abs(decoded[i]-(region.x()+(firstX+lastX)/2.)/101.)<1e-6);
                QVERIFY(std::abs(decoded[i+1]-(region.y()+(firstY+lastY)/2.)/67.)<1e-6);
                QCOMPARE(decoded[i+2],2.f);QCOMPARE(decoded[i+3],1.f);
            }
            if(!previous.isEmpty()) QCOMPARE(decoded,previous);
            previous=decoded;
        }
    }
};
int main(int argc,char **argv) {
    QCoreApplication app(argc,argv);
    if(app.arguments().size()==4&&app.arguments()[1]=="--decode") return runWorker(app.arguments()[2],app.arguments()[3]);
    PreviewMathTests tests;return QTest::qExec(&tests,argc,argv);
}
#include "test_preview_math.moc"
