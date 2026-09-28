#include "gallery.h"
#include "catalog.h"
#include "decode.h"
#include "worker.h"
#include <QtTest>
#include <QApplication>
#include <QComboBox>
#include <QLineEdit>
#include <QListView>
#include <QCheckBox>
#include <QSlider>
#include <QTemporaryDir>
#include <QDir>
#include <QFile>
#include <QElapsedTimer>
#include <algorithm>
#include <QSettings>
#include <OpenImageIO/imageio.h>
using namespace hdr;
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
private slots:
    void initTestCase() { qRegisterMetaType<Entries>(); qRegisterMetaType<DecodeResult>(); }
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
        auto background=window.findChild<QCheckBox*>("backgroundDecode");QVERIFY(background);background->setChecked(true);
        auto completed=[&] {const auto entries=catalog.entries();return entries.size()==2 && std::all_of(entries.begin(),entries.end(),[](const Entry &e){return e.status!="pending";});};
        QTRY_VERIFY_WITH_TIMEOUT(completed(),20000);
        int ready=0,errors=0;for(const auto &e:catalog.entries()) {if(e.status=="ready"){++ready;QCOMPARE(e.width,4);QVERIFY(QFile::exists(decoder.thumbnailPath(e)));}else{++errors;QVERIFY(!e.error.isEmpty());}}
        QCOMPARE(ready,1);QCOMPARE(errors,1);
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
    QApplication app(argc,argv);app.setOrganizationName("HDRShelfTests");app.setApplicationName("GalleryTests");
    QTemporaryDir settings;QSettings::setDefaultFormat(QSettings::IniFormat);QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,settings.path());
    GalleryTests tests;return QTest::qExec(&tests,argc,argv);
}
#include "test_gallery.moc"
