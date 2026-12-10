#include "types.h"
#include "catalog.h"
#include "scan.h"
#include "worker.h"
#include "decode.h"
#include <QtTest>
#include <QTemporaryDir>
#include <QJsonDocument>
#include <QJsonArray>
#include <QProcess>
#include <OpenImageIO/imageio.h>
#include <cmath>
#include <limits>
#ifdef Q_OS_WIN
#include <windows.h>
#endif
using namespace hdr;
class CoreTests:public QObject {
    Q_OBJECT
    QTemporaryDir temp;
    QString sample(const QString &name,bool tiled=false,int x=0,int y=0,OIIO::TypeDesc type=OIIO::TypeDesc::HALF,bool gradient=false) {
        auto path=temp.filePath(name); OIIO::ImageSpec spec(64,32,3,type); spec.x=x;spec.y=y;spec.full_x=x;spec.full_y=y;
        if(tiled){spec.tile_width=16;spec.tile_height=16;}
        auto out=OIIO::ImageOutput::create(path.toStdString());
        if(!out || !out->open(path.toStdString(),spec)) return {};
        std::vector<float> pixels(64*32*3);
        for(int i=0;i<64*32;++i){pixels[i*3]=gradient?float(i%64)/64:2.f;pixels[i*3+1]=gradient?float(i/64)/32:.18f;pixels[i*3+2]=.01f;}
        if(!out->write_image(OIIO::TypeDesc::FLOAT,pixels.data())||!out->close()) return {};
        return path;
    }
    QJsonObject run(const QString &path,QJsonArray region={}) {
        const auto request=temp.filePath("request.json"),response=temp.filePath("response.json");
        QFile::remove(response); QFile f(request); if(!f.open(QIODevice::WriteOnly)) return {};
        QJsonObject req{{"path",path},{"version",fileVersion(path)},{"edge",64}};if(!region.isEmpty())req["region"]=region;
        f.write(QJsonDocument(req).toJson());f.close();
        QProcess p;p.start(QCoreApplication::applicationFilePath(),{"--decode",request,response});
        if(!p.waitForFinished(30000)||p.exitCode()!=0) return {{"error","worker failed"}};
        QFile result(response);if(!result.open(QIODevice::ReadOnly))return {};return QJsonDocument::fromJson(result.readAll()).object();
    }
private slots:
    void initTestCase(){qRegisterMetaType<Entries>();qRegisterMetaType<DecodeResult>();QVERIFY(temp.isValid());}
    void managedWorkerHonorsCleanupLock() {
        QTemporaryDir job;const auto source=sample("managed-job.exr");QVERIFY(!source.isEmpty());
        const auto request=job.filePath("request.json"),response=job.filePath("response.json");
        QFile file(request);QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(QJsonDocument(QJsonObject{{"managedJob",true},{"path",source},{"version",fileVersion(source)},{"edge",64}}).toJson());file.close();
        QLockFile lock(job.path()+".worker.lock");lock.setStaleLockTime(0);QVERIFY(lock.tryLock(0));
        QProcess worker;worker.start(QCoreApplication::applicationFilePath(),{"--decode",request,response});
        QVERIFY(worker.waitForFinished(30000));QCOMPARE(worker.exitStatus(),QProcess::NormalExit);QCOMPARE(worker.exitCode(),2);
        QVERIFY(!QFileInfo::exists(response));QVERIFY(!QFileInfo::exists(response+".float"));QVERIFY(QFileInfo::exists(source));
        lock.unlock();worker.start(QCoreApplication::applicationFilePath(),{"--decode",request,response});
        QVERIFY(worker.waitForFinished(30000));QCOMPARE(worker.exitCode(),0);QVERIFY(QFileInfo::exists(response+".float"));
        QVERIFY(!QFileInfo::exists(job.path()+".worker.lock"));
    }
    void displayPathFallback() {
        Entry e; e.path="C:/key/fallback.hdr"; QCOMPARE(entryDisplayPath(e),e.path);
        e.displayPath="C:/Key/FallBack.HDR"; QCOMPARE(entryDisplayPath(e),e.displayPath);
        QCOMPARE(e.path,QString("C:/key/fallback.hdr"));
    }
    void toneMapping(){
        FloatImage f{1,1,QRect(0,0,1,1),{1.f,0.f,std::numeric_limits<float>::quiet_NaN(),.5f}};
        auto p=toneMap(f,0,true).pixelColor(0,0);QVERIFY(std::abs(p.red()-188)<=1);QCOMPARE(p.green(),0);QCOMPARE(p.blue(),0);QVERIFY(std::abs(p.alpha()-128)<=1);
        QVERIFY(toneMap(f,1,true).pixelColor(0,0).red()>p.red());QCOMPARE(toneMap(f,0,false).pixelColor(0,0).red(),255);
        f.pixels={.18f,.18f,.18f,1};QVERIFY(std::abs(autoExposure(f))<.001);
    }
    void paths(){QVERIFY(inside("/a/b/c","/a/b"));QVERIFY(!inside("/a/bb","/a/b"));QVERIFY(inside("/a","/"));}
    void decodeFormats_data(){QTest::addColumn<QString>("ext");QTest::addColumn<bool>("tiled");QTest::newRow("hdr")<<"hdr"<<false;QTest::newRow("half-exr")<<"exr"<<false;QTest::newRow("tiled-exr")<<"exr"<<true;}
    void decodeFormats(){QFETCH(QString,ext);QFETCH(bool,tiled);auto path=sample("sample."+ext,tiled);QVERIFY(!path.isEmpty());auto r=run(path);QVERIFY2(r["error"].toString().isEmpty(),qPrintable(r["error"].toString()));QCOMPARE(r["width"].toInt(),64);QCOMPARE(r["metadata"].toObject()["channels"].toInt(),3);}
    void offsetAndRegion(){auto path=sample("offset.exr",true,-16,24,OIIO::TypeDesc::FLOAT,true);QVERIFY(!path.isEmpty());auto r=run(path,{5,3,20,10});QVERIFY2(r["error"].toString().isEmpty(),qPrintable(r["error"].toString()));QCOMPARE(r["width"].toInt(),20);QCOMPARE(r["height"].toInt(),10);QCOMPARE(r["metadata"].toObject()["x"].toInt(),-16);
        QFile floats(temp.filePath("response.json.float"));QVERIFY(floats.open(QIODevice::ReadOnly));float rgba[4]{};QCOMPARE(floats.read(reinterpret_cast<char *>(rgba),sizeof(rgba)),qint64(sizeof(rgba)));
        QVERIFY(std::abs(rgba[0]-5.f/64)<.0001f);QVERIFY(std::abs(rgba[1]-3.f/32)<.0001f);
    }
    void thumbnailScanlineBatchesPreservePixels() {
        constexpr int width=17,height=259;QVector<float> source(width*height*3);
        const float nonfinite[]={std::numeric_limits<float>::quiet_NaN(),std::numeric_limits<float>::infinity(),-std::numeric_limits<float>::infinity()};
        for(int y=0;y<height;++y)for(int x=0;x<width;++x){const int i=(y*width+x)*3;source[i]=nonfinite[y%3];source[i+1]=-3.f;source[i+2]=float(y);}
        for(bool tiled:{false,true}) {
            const auto path=temp.filePath(tiled?"batches-tiled.exr":"batches-scanline.exr");OIIO::ImageSpec spec(width,height,3,OIIO::TypeDesc::FLOAT);spec.x=-5;spec.y=11;spec.full_x=-5;spec.full_y=11;if(tiled){spec.tile_width=16;spec.tile_height=16;}
            auto output=OIIO::ImageOutput::create(path.toStdString());QVERIFY(output);QVERIFY(output->open(path.toStdString(),spec));QVERIFY(output->write_image(OIIO::TypeDesc::FLOAT,source.constData()));QVERIFY(output->close());
            const auto result=run(path);QVERIFY2(result["error"].toString().isEmpty(),qPrintable(result["error"].toString()));QCOMPARE(result["width"].toInt(),5);QCOMPARE(result["height"].toInt(),64);
            QFile file(temp.filePath("response.json.float"));QVERIFY(file.open(QIODevice::ReadOnly));QVector<float> pixels(5*64*4);QCOMPARE(file.read(reinterpret_cast<char *>(pixels.data()),pixels.size()*sizeof(float)),qint64(pixels.size()*sizeof(float)));
            for(int y=0;y<64;++y)for(int x=0;x<5;++x){const int i=(y*5+x)*4;const int first=(y*height+63)/64,last=((y+1)*height+63)/64-1;QCOMPARE(pixels[i],0.f);QCOMPARE(pixels[i+1],-3.f);QCOMPARE(pixels[i+2],float(first+last)/2);QCOMPARE(pixels[i+3],1.f);}
        }
    }
    void corruptDoesNotStopNext(){auto path=temp.filePath("bad.exr");QFile f(path);QVERIFY(f.open(QIODevice::WriteOnly));f.write("bad data");f.close();QCOMPARE(run(path)["code"].toString(),QString("corrupt"));auto good=sample("after.exr");QVERIFY(run(good)["error"].toString().isEmpty());}
    void large16K(){
        const auto path=temp.filePath("large16k.exr");
        OIIO::ImageSpec spec(16384,8192,3,OIIO::TypeDesc::HALF);
        auto output=OIIO::ImageOutput::create(path.toStdString());QVERIFY(output);QVERIFY(output->open(path.toStdString(),spec));
        std::vector<float> row(16384*3,.18f);
        for(int y=0;y<8192;++y) QVERIFY(output->write_scanline(y,0,OIIO::TypeDesc::FLOAT,row.data()));
        QVERIFY(output->close());
        auto r=run(path);QVERIFY2(r["error"].toString().isEmpty(),qPrintable(r["error"].toString()));
        QCOMPARE(r["metadata"].toObject()["width"].toInt(),16384);QCOMPARE(r["width"].toInt(),64);QCOMPARE(r["height"].toInt(),32);
    }
    void unsupportedChannels(){
        auto path=temp.filePath("layers.exr"); OIIO::ImageSpec spec(4,4,5,OIIO::TypeDesc::FLOAT);
        auto out=OIIO::ImageOutput::create(path.toStdString());QVERIFY(out);QVERIFY(out->open(path.toStdString(),spec));
        std::vector<float> pixels(4*4*5,1.f);QVERIFY(out->write_image(OIIO::TypeDesc::FLOAT,pixels.data()));QVERIFY(out->close());
        QCOMPARE(run(path)["code"].toString(),QString("unsupported"));
    }
    void decoderQueueSurvivesFailure(){
        auto bad=temp.filePath("queue-bad.exr");QFile f(bad);QVERIFY(f.open(QIODevice::WriteOnly));f.write("bad");f.close();
        auto good=sample("queue-good.exr");DecodeService decoder(temp.filePath("thumbs"));QSignalSpy results(&decoder,&DecodeService::ready);
        Entry a;a.path=bad;a.version=fileVersion(bad);Entry b;b.path=good;b.version=fileVersion(good);
        decoder.request(a);decoder.request(b);QTRY_COMPARE_WITH_TIMEOUT(results.size(),2,15000);
        QCOMPARE(qvariant_cast<DecodeResult>(results[0][0]).code,QString("corrupt"));
        QVERIFY(qvariant_cast<DecodeResult>(results[1][0]).error.isEmpty());QVERIFY(QFile::exists(decoder.thumbnailPath(b)));
    }
    void fullPreviewReportsCurrentVersionAndUnavailableSources(){
        const auto root=temp.filePath("source-check");QVERIFY(QDir().mkpath(root));
        Entry entry;entry.path=sample("source-check/scene.exr");QVERIFY(!entry.path.isEmpty());
        entry.version=fileVersion(entry.path);
        QFile file(entry.path);QVERIFY(file.open(QIODevice::Append));QCOMPARE(file.write("revision"),qint64(8));file.close();
        const auto current=fileVersion(entry.path);QVERIFY(current!=entry.version);
        DecodeService decoder(temp.filePath("source-check-cache"));QSignalSpy results(&decoder,&DecodeService::ready);
        decoder.requestFull(entry,{root});QTRY_COMPARE_WITH_TIMEOUT(results.size(),1,15000);
        const auto changed=qvariant_cast<DecodeResult>(results.takeFirst()[0]);
        QCOMPARE(changed.code,"changed");QCOMPARE(changed.metadata["sourceVersion"].toString(),current);
        QCOMPARE(changed.metadata["sourceSize"].toInteger(),QFileInfo(entry.path).size());QVERIFY(!changed.image);
        QVERIFY(QFile::remove(entry.path));
        decoder.requestFull(entry,{root});QTRY_COMPARE_WITH_TIMEOUT(results.size(),1,15000);
        QCOMPARE(qvariant_cast<DecodeResult>(results.takeFirst()[0]).code,"missing");
        QVERIFY(QDir().rmdir(root));
        decoder.requestFull(entry,{root});QTRY_COMPARE_WITH_TIMEOUT(results.size(),1,15000);
        QCOMPARE(qvariant_cast<DecodeResult>(results.takeFirst()[0]).code,"offline");
    }
    void workerCrashRecovery(){
        auto crash=sample("crash-fixture.exr"),good=sample("recovery.exr");
        DecodeService decoder(temp.filePath("recovery-cache"));QSignalSpy results(&decoder,&DecodeService::ready);
        Entry a;a.path=crash;a.version=fileVersion(crash);Entry b;b.path=good;b.version=fileVersion(good);
        decoder.request(a);decoder.request(b);QTRY_COMPARE_WITH_TIMEOUT(results.size(),2,15000);
        QCOMPARE(qvariant_cast<DecodeResult>(results[0][0]).code,QString("decoder_crash"));
        QVERIFY(qvariant_cast<DecodeResult>(results[1][0]).error.isEmpty());
    }
    void workerTimeoutAndProtocolRecovery(){
        const auto slow=sample("timeout-fixture.exr"),bad=sample("protocol-fixture.exr"),oversized=sample("oversized-response.exr"),good=sample("timeout-recovery.exr");
        DecodeService decoder(temp.filePath("timeout-cache"));decoder.setWorkerTimeout(3000);
        QSignalSpy results(&decoder,&DecodeService::ready);
        for(const auto &path:{slow,bad,oversized,good}){Entry e;e.path=path;e.version=fileVersion(path);decoder.request(e);}
        QTRY_COMPARE_WITH_TIMEOUT(results.size(),4,15000);
        QCOMPARE(qvariant_cast<DecodeResult>(results[0][0]).code,QString("timeout"));
        QCOMPARE(qvariant_cast<DecodeResult>(results[1][0]).code,QString("protocol"));
        QCOMPARE(qvariant_cast<DecodeResult>(results[2][0]).code,QString("protocol"));
        const auto recovered=qvariant_cast<DecodeResult>(results[3][0]);
        QCOMPARE(recovered.path,good);QVERIFY2(recovered.error.isEmpty(),qPrintable(recovered.error));
        QTRY_VERIFY(decoder.isIdle());
        QCOMPARE(QDir(temp.filePath("work")).entryList({"job-*"},QDir::Dirs|QDir::NoDotAndDotDot).size(),0);
    }
    void canceledDecodeDropsResult(){
        auto path=sample("cancel.exr");DecodeService decoder(temp.filePath("cancel-cache"));QSignalSpy results(&decoder,&DecodeService::ready);
        Entry e;e.path=path;e.version=fileVersion(path);decoder.request(e,true);decoder.cancelAll();
        QTest::qWait(100);QCOMPARE(results.size(),0);
        decoder.request(e);QTRY_COMPARE_WITH_TIMEOUT(results.size(),1,15000);QVERIFY(!qvariant_cast<DecodeResult>(results[0][0]).preview);
    }
    void killedWorkerLeavesNoJobLocks_data(){QTest::addColumn<QString>("action");for(const auto &name:{"cancel","destroy","timeout"})QTest::newRow(name)<<QString(name);}
    void killedWorkerLeavesNoJobLocks(){
        QFETCH(QString,action);QTemporaryDir storage;const auto path=sample("locked-worker-fixture.exr");
        auto decoder=std::make_unique<DecodeService>(storage.filePath("cache"));if(action=="timeout")decoder->setWorkerTimeout(1500);
        Entry entry;entry.path=path;entry.version=fileVersion(path);decoder->requestFull(entry);
        QDir work(storage.filePath("work"));
        QTRY_COMPARE_WITH_TIMEOUT(work.entryList({"*.worker.lock"},QDir::Files).size(),1,5000);
        if(action=="destroy")decoder.reset();
        else {if(action=="cancel")decoder->cancelAll();QTRY_VERIFY_WITH_TIMEOUT(decoder->isIdle(),5000);}
        QCOMPARE(work.entryList(QDir::AllEntries|QDir::NoDotAndDotDot).size(),0);
        QVERIFY(QFileInfo::exists(path));
    }
    void cancelRunningWorker(){
        auto path=sample("cancel-running-fixture.exr"),good=sample("after-cancel.exr");
        DecodeService decoder(temp.filePath("running-cancel-cache"));QSignalSpy started(&decoder,&DecodeService::started),results(&decoder,&DecodeService::ready);
        Entry e;e.path=path;e.version=fileVersion(path);decoder.request(e,true);
        QVERIFY(started.wait(5000));decoder.cancelAll();e.path=good;e.version=fileVersion(good);decoder.request(e);
        QTRY_COMPARE_WITH_TIMEOUT(results.size(),1,15000);const auto result=qvariant_cast<DecodeResult>(results[0][0]);QCOMPARE(result.path,good);QVERIFY(result.error.isEmpty());
    }
    void catalogPersistenceAndChange(){
        auto dir=temp.filePath("catalog");auto path=sample("catalog.exr");Entry e;e.path=normalizedPath(path);e.version=fileVersion(path);e.size=QFileInfo(path).size();e.format="exr";
        {Catalog c(dir);QVERIFY2(c.open(),qPrintable(c.error()));c.addRoot(temp.path());c.upsert({e,e});QCOMPARE(c.entries().size(),1);c.setFavorites({e},true);DecodeResult r;r.path=e.path;r.version=e.version;r.metadata={{"width",64},{"height",32},{"channels",3},{"color","linear"}};c.decoded(r);QCOMPARE(c.entries()[0].width,64);e.version+="changed";c.upsert({e});QCOMPARE(c.entries()[0].width,0);QVERIFY(c.entries()[0].favorite);c.decoded(r);QCOMPARE(c.entries()[0].width,0);}
        {Catalog c(dir);QVERIFY(c.open());QVERIFY(c.entries()[0].favorite);c.removeRoot(normalizedPath(temp.path()));QVERIFY(c.entries().isEmpty());QVERIFY(QFile::exists(path));c.addRoot(temp.path());c.upsert({e});QVERIFY(c.entries()[0].favorite);}
    }
    void favoriteBackupRecovery(){
        const auto dir=temp.filePath("favorite-recovery"),path=sample("favorite.exr");
        Entry e;e.path=normalizedPath(path);e.version=fileVersion(path);e.format="exr";
        {Catalog c(dir);QVERIFY(c.open());c.addRoot(temp.path());c.upsert({e});QVERIFY(!c.entries()[0].favorite);}
        QFile backup(dir+"/favorites.json");QVERIFY(backup.open(QIODevice::WriteOnly));backup.write(QJsonDocument(QJsonObject{{e.path,true}}).toJson());backup.close();
        {Catalog c(dir);QVERIFY(c.open());QVERIFY(c.entries()[0].favorite);}
    }
    void unreadableFavoritesPreserveData(){
#ifdef Q_OS_WIN
        QSKIP("Windows deny-read ACL scenario requires native ACL fixture");
#else
        const auto dir=temp.filePath("unreadable-backup"),path=sample("unreadable.exr");
        Entry e;e.path=normalizedPath(path);e.version=fileVersion(path);e.format="exr";
        {Catalog c(dir);QVERIFY(c.open());c.addRoot(temp.path());c.upsert({e});c.setFavorites({e},true);}
        QFile backup(dir+"/favorites.json");QVERIFY(backup.setPermissions(QFileDevice::WriteOwner));
        {Catalog c(dir);QVERIFY(!c.open());QVERIFY(c.error().contains("收藏备份"));}
        QVERIFY(backup.setPermissions(QFileDevice::ReadOwner|QFileDevice::WriteOwner));
        {Catalog c(dir);QVERIFY(c.open());QVERIFY(c.entries()[0].favorite);}
#endif
    }
    void associatedAlpha(){
        const auto path=temp.filePath("alpha.exr");OIIO::ImageSpec spec(128,64,4,OIIO::TypeDesc::HALF);
        auto out=OIIO::ImageOutput::create(path.toStdString());QVERIFY(out);QVERIFY(out->open(path.toStdString(),spec));
        std::vector<float> pixels(128*64*4,0);
        for(int i=0;i<128*64;++i) {const float alpha=i%2?0.f:.5f;pixels[i*4]=alpha;pixels[i*4+3]=alpha;}
        QVERIFY(out->write_image(OIIO::TypeDesc::FLOAT,pixels.data()));QVERIFY(out->close());
        auto r=run(path);QVERIFY(r["error"].toString().isEmpty());
        QFile floats(temp.filePath("response.json.float"));QVERIFY(floats.open(QIODevice::ReadOnly));float rgba[4]{};QCOMPARE(floats.read(reinterpret_cast<char *>(rgba),sizeof(rgba)),qint64(sizeof(rgba)));
        QVERIFY(std::abs(rgba[0]-1.f)<.001f);QVERIFY(std::abs(rgba[3]-.25f)<.001f);
    }
    void cacheWriteFailureIsReported(){
        const auto path=sample("cache-failure.exr"),cache=temp.filePath("blocked-cache");
        QFile blocker(cache);QVERIFY(blocker.open(QIODevice::WriteOnly));blocker.write("x");blocker.close();
        DecodeService decoder(cache);QSignalSpy results(&decoder,&DecodeService::ready);
        Entry e;e.path=path;e.version=fileVersion(path);decoder.request(e);
        QTRY_COMPARE_WITH_TIMEOUT(results.size(),1,15000);QCOMPARE(qvariant_cast<DecodeResult>(results[0][0]).code,QString("cache_io"));
        QVERIFY(QFile::remove(cache));QVERIFY(QDir().mkpath(cache));decoder.request(e);
        QTRY_COMPARE_WITH_TIMEOUT(results.size(),2,15000);QVERIFY(qvariant_cast<DecodeResult>(results[1][0]).error.isEmpty());QVERIFY(QFile::exists(decoder.thumbnailPath(e)));
    }
    void canceledThumbnailCanBeRequestedAgain(){
        const auto path=sample("cancel-retry.exr");DecodeService decoder(temp.filePath("cancel-retry-cache"));
        Entry e;e.path=path;e.version=fileVersion(path);QSignalSpy results(&decoder,&DecodeService::ready);
        bool restarted=false;quint64 first=0,second=0;
        connect(&decoder,&DecodeService::started,this,[&](quint64 id){if(restarted)return;restarted=true;first=id;decoder.cancelAll();second=decoder.request(e);});
        decoder.request(e);QTRY_COMPARE_WITH_TIMEOUT(results.size(),1,15000);
        QVERIFY(second!=first);QCOMPARE(qvariant_cast<DecodeResult>(results[0][0]).id,second);QVERIFY(qvariant_cast<DecodeResult>(results[0][0]).error.isEmpty());
    }
    void scanOverlapExclude(){
        const auto root=temp.filePath("scan");QDir().mkpath(root+"/nested");QDir().mkpath(root+"/excluded");
        for(const auto &p:QStringList{root+"/one.HDR",root+"/nested/two.exr",root+"/excluded/skip.exr"}){QFile f(p);QVERIFY(f.open(QIODevice::WriteOnly));f.write("x");}
        ScanService scan;QSignalSpy done(&scan,&ScanService::finished);Entries all;connect(&scan,&ScanService::batch,this,[&](const Entries &e){all+=e;});
        scan.start({root,root+"/nested"},{root+"/excluded"},{});QVERIFY(done.wait(5000));QCOMPARE(all.size(),2);
        for(const auto &entry:all) {
            const QFileInfo info(entry.path);
            const auto previousTimestamp=info.lastModified().toMSecsSinceEpoch();
            QCOMPARE(entry.modified,previousTimestamp);
            QCOMPARE(entry.version,fileVersion(entry.path));
            QVERIFY(entry.version.startsWith(QString::number(info.size())+':'+QString::number(previousTimestamp)+':'));
            QVERIFY(entry.version.endsWith(':'+physicalIdentity(entry.path)));
        }
    }
};
int main(int argc,char **argv){QCoreApplication app(argc,argv);if(argc==4&&app.arguments()[1]=="--decode"){
    QFile req(app.arguments()[2]);if(!req.open(QIODevice::ReadOnly)) return 2;
    auto path=QJsonDocument::fromJson(req.readAll()).object()["path"].toString();req.close();
    // Fault injection is only in the test executable, never the production decoder.
    if(QFileInfo(path).fileName()=="locked-worker-fixture.exr") {
        QLockFile lock(QFileInfo(app.arguments()[2]).absolutePath()+".worker.lock");lock.setStaleLockTime(0);
        if(!lock.tryLock(0))return 2;QThread::msleep(10000);return 0;
    }
    if(QFileInfo(path).fileName()=="crash-fixture.exr") {
#ifdef Q_OS_WIN
        TerminateProcess(GetCurrentProcess(),0xC0000005);
#else
        std::abort();
#endif
    }
    if(QFileInfo(path).fileName()=="timeout-fixture.exr") QThread::msleep(10000);
    if(QFileInfo(path).fileName()=="oversized-response.exr") {QFile out(app.arguments()[3]);if(!out.open(QIODevice::WriteOnly))return 2;out.write(QByteArray(1024*1024+1,'x'));return 0;}
    if(QFileInfo(path).fileName()=="protocol-fixture.exr") {
        QFile out(app.arguments()[3]);if(!out.open(QIODevice::WriteOnly))return 2;out.write("{broken");return 0;
    }
    if(QFileInfo(path).fileName()=="cancel-running-fixture.exr") QThread::msleep(5000);
    return runWorker(app.arguments()[2],app.arguments()[3]);
}CoreTests tests;return QTest::qExec(&tests,argc,argv);}
#include "test_core.moc"
