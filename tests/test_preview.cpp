#include "preview.h"
#include "worker.h"
#include <QtTest>
#include <QApplication>
#include <QTemporaryDir>
#include <QGraphicsView>
#include <QDoubleSpinBox>
#include <QSlider>
#include <QComboBox>
#include <QPushButton>
#include <QSettings>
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
    Entry fixture(const QString &name,int width=2048,int height=1024,float value=.5f,float alpha=1.f) {
        Entry e;e.path=temp.filePath(name);e.format="exr";e.width=width;e.height=height;e.status="ready";
        auto output=OIIO::ImageOutput::create(e.path.toUtf8().toStdString());if(!output)return {};
        OIIO::ImageSpec spec(width,height,4,OIIO::TypeDesc::HALF);spec.tile_width=64;spec.tile_height=64;
        QVector<float> pixels(width*height*4);for(int i=0;i<pixels.size();i+=4){pixels[i]=pixels[i+1]=pixels[i+2]=value;pixels[i+3]=alpha;}
        if(!output->open(e.path.toUtf8().toStdString(),spec)||!output->write_image(OIIO::TypeDesc::FLOAT,pixels.data())||!output->close())return {};
        e.version=fileVersion(e.path);return e;
    }
private slots:
    void initTestCase(){qRegisterMetaType<DecodeResult>();}
    void proxyRegionAndExposure(){
        const auto e=fixture("large.exr");QVERIFY(!e.version.isEmpty());
        PreviewDialog dialog({e},0,temp.filePath("cache"));QSignalSpy shown(&dialog,&PreviewDialog::imageDisplayed);QSignalSpy errors(&dialog,&PreviewDialog::previewError);dialog.show();
        QTRY_VERIFY_WITH_TIMEOUT(!shown.isEmpty(),20000);QVERIFY(errors.isEmpty());
        dialog.actualSize();QTRY_VERIFY_WITH_TIMEOUT(!dialog.displayedRegion().isEmpty()&&dialog.displayedRegion().width()<e.width,15000);
        QVERIFY(dialog.zoomScale()>0);
        auto *view=dialog.findChild<QGraphicsView*>("previewView");QVERIFY(view);
        const QPoint anchor=view->viewport()->rect().center()+QPoint(45,25);const auto before=view->mapToScene(anchor);
        QWheelEvent wheel(QPointF(anchor),QPointF(view->viewport()->mapToGlobal(anchor)),QPoint(),QPoint(0,120),Qt::NoButton,Qt::NoModifier,Qt::NoScrollPhase,false);
        QApplication::sendEvent(view->viewport(),&wheel);const auto after=view->mapToScene(anchor);
        QVERIFY2(QLineF(before,after).length()<4,"Zoom should retain the cursor anchor away from view boundaries");
        const QPoint start=view->viewport()->rect().center(),end=start+QPoint(60,30);
        const auto sceneBefore=view->mapToScene(start);
        QTest::mousePress(view->viewport(),Qt::LeftButton,Qt::NoModifier,start);
        QMouseEvent move(QEvent::MouseMove,QPointF(end),QPointF(view->viewport()->mapToGlobal(end)),Qt::NoButton,Qt::LeftButton,Qt::NoModifier);
        QApplication::sendEvent(view->viewport(),&move);QTest::mouseRelease(view->viewport(),Qt::LeftButton,Qt::NoModifier,end);
        QVERIFY(QLineF(sceneBefore,view->mapToScene(start)).length()>15);
        dialog.fitImage();QTRY_VERIFY_WITH_TIMEOUT(!dialog.renderBusy(),15000);
        auto *ev=dialog.findChild<QDoubleSpinBox*>("previewExposure");auto *slider=dialog.findChild<QSlider*>("previewExposureSlider");auto *mapping=dialog.findChild<QComboBox*>("previewToneMapping");
        QVERIFY(ev&&slider&&mapping);
        QElapsedTimer feedback;feedback.start();
        ev->setValue(8);ev->setValue(-8);ev->setValue(2);
        QTRY_VERIFY_WITH_TIMEOUT(!dialog.renderBusy(),15000);QCOMPARE(slider->value(),200);
        const auto centerColor=[&]{const auto image=view->viewport()->grab().toImage();return image.pixelColor(image.width()/2,image.height()/2);};
        QTRY_VERIFY_WITH_TIMEOUT(centerColor().red()>=210&&centerColor().red()<=215,10000);
        qInfo()<<"1536 proxy latest-exposure UI feedback ms:"<<feedback.elapsed();
        mapping->setCurrentIndex(1);QTRY_VERIFY_WITH_TIMEOUT(!dialog.renderBusy(),15000);QTRY_COMPARE(centerColor().red(),255);
        auto *reset=dialog.findChild<QPushButton*>("previewReset");QVERIFY(reset);reset->click();
        QTRY_VERIFY_WITH_TIMEOUT(!dialog.renderBusy(),15000);QCOMPARE(ev->value(),0.);QCOMPARE(mapping->currentIndex(),0);
        auto *automatic=dialog.findChild<QPushButton*>("previewAutoExposure");QVERIFY(automatic);automatic->click();
        QTRY_VERIFY_WITH_TIMEOUT(!dialog.renderBusy(),15000);QVERIFY(std::abs(ev->value()+1.47)<.03);
        auto *full=dialog.findChild<QPushButton*>("previewFullscreen");QVERIFY(full);full->click();QTRY_VERIFY(dialog.isFullScreen());QTest::keyClick(&dialog,Qt::Key_Escape);QTRY_VERIFY(!dialog.isFullScreen());QVERIFY(dialog.isVisible());
        reset->click();QTRY_VERIFY_WITH_TIMEOUT(!dialog.renderBusy(),15000);
        if(!qEnvironmentVariableIsEmpty("HDRSHELF_PREVIEW_SCREENSHOT"))dialog.grab().save(qEnvironmentVariable("HDRSHELF_PREVIEW_SCREENSHOT"));
    }
    void transparentRegionIsCompositedOnce(){
        const auto e=fixture("alpha.exr",2048,1024,.25f,.5f);
        PreviewDialog dialog({e},0,temp.filePath("cache"));QSignalSpy shown(&dialog,&PreviewDialog::imageDisplayed);dialog.show();
        QTRY_VERIFY_WITH_TIMEOUT(!shown.isEmpty(),20000);dialog.actualSize();
        QTRY_VERIFY_WITH_TIMEOUT(!dialog.displayedRegion().isEmpty(),15000);QTRY_VERIFY_WITH_TIMEOUT(!dialog.renderBusy(),15000);
        auto *view=dialog.findChild<QGraphicsView*>("previewView");QVERIFY(view);
        const auto image=view->viewport()->grab().toImage();const int red=image.pixelColor(image.width()/2,image.height()/2).red();
        // sRGB(toneMap(.5)) ~=156 at alpha .5 over checker 66 or 98.
        QVERIFY2((red>=109&&red<=113)||(red>=125&&red<=129),qPrintable(QString("Unexpected alpha composite: %1").arg(red)));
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
    QApplication app(argc,argv);app.setOrganizationName("HDRShelfTests");app.setApplicationName("PreviewTests");QTemporaryDir settings;QSettings::setDefaultFormat(QSettings::IniFormat);QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,settings.path());
    PreviewTests tests;return QTest::qExec(&tests,argc,argv);
}
#include "test_preview.moc"
