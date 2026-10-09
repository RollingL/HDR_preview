#include "catalog.h"
#include "decode.h"
#include "scan.h"
#include "worker.h"
#include <QApplication>
#include <QDir>
#include <QDateTime>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QSysInfo>
#include <QTemporaryDir>
#include <QTimer>
#include <QTimeZone>
#ifdef Q_OS_UNIX
#include <sys/stat.h>
#endif
#include <OpenImageIO/imageio.h>
#include <cstdio>
#include <cmath>
#include <stdexcept>

using namespace hdr;
namespace {
constexpr int Width=4096,Height=2048,Files=10000,Runs=6;
void require(bool ok,const QString &message){if(!ok)throw std::runtime_error(message.toStdString());}
void writeFixture(const QString &path,const QByteArray &bytes){
    require(!QFileInfo(path).isSymLink()&&!QFileInfo(path).isJunction(),"Fixture file must not be a link: "+path);
    if(QFileInfo::exists(path)){QFile file(path);require(file.open(QIODevice::ReadOnly)&&file.readAll()==bytes,"Existing fixture differs: "+path);return;}
    QSaveFile file(path);require(file.open(QIODevice::WriteOnly)&&file.write(bytes)==bytes.size()&&file.commit(),"Cannot write fixture: "+path);
}
void imageFixture(const QString &path,bool exr,int width=Width,int height=Height){
    require(!QFileInfo(path).isSymLink()&&!QFileInfo(path).isJunction(),"Fixture image must not be a link: "+path);
    if(QFileInfo::exists(path)){
        auto input=OIIO::ImageInput::open(path.toStdString());require(bool(input),"Cannot read existing image: "+path);
        const auto &spec=input->spec();require(spec.width==width&&spec.height==height&&spec.nchannels==3,"Existing image has wrong dimensions: "+path);
        require(input->close(),"Cannot close existing image: "+path);return;
    }
    auto out=OIIO::ImageOutput::create(path.toStdString());require(bool(out),"Cannot create image writer: "+path);
    OIIO::ImageSpec spec(width,height,3,exr?OIIO::TypeDesc::HALF:OIIO::TypeDesc::FLOAT);if(exr)spec.attribute("compression","zip");
    require(out->open(path.toStdString(),spec),"Cannot open image output: "+path);
    QVector<float> row(width*3);
    for(int y=0;y<height;++y){
        for(int x=0;x<width;++x)for(int c=0;c<3;++c){const quint32 value=quint32(x)*1664525u+quint32(y)*1013904223u+quint32(c)*2246822519u;row[x*3+c]=0.01f+float((value^(value>>13))&65535u)/4096.f;}
        require(out->write_scanline(y,0,OIIO::TypeDesc::FLOAT,row.constData()),"Cannot write image pixels: "+path);
    }
    require(out->close(),"Cannot finish image: "+path);
}
QJsonObject metadataRound(const QStringList &paths){
    QElapsedTimer timer;qint64 characters=0;timer.start();
    for(const auto &path:paths)characters+=normalizedPath(path).size();const auto normalizedNs=timer.nsecsElapsed();
    timer.restart();for(const auto &path:paths)characters+=displayPathForFile(path).size();const auto displayNs=timer.nsecsElapsed();
    timer.restart();for(const auto &path:paths)characters+=fileVersion(path).size();const auto versionNs=timer.nsecsElapsed();
    require(characters>0,"Metadata pass returned no data");
    QJsonObject result{{"normalized_path_ms",double(normalizedNs)/1e6},{"display_path_ms",double(displayNs)/1e6},{"file_version_ms",double(versionNs)/1e6},{"characters",characters}};
    int regular=0;timer.restart();for(const auto &path:paths){QFileInfo file(path);regular+=file.exists()&&file.isFile();}result["qt_exists_is_file_ms"]=double(timer.nsecsElapsed())/1e6;require(regular==paths.size(),"Metadata fixture missing");
    qint64 checksum=0;timer.restart();for(const auto &path:paths)checksum+=QFileInfo(path).size();result["qt_size_ms"]=double(timer.nsecsElapsed())/1e6;
    timer.restart();for(const auto &path:paths)checksum+=QFileInfo(path).lastModified().toMSecsSinceEpoch();result["qt_last_modified_local_ms"]=double(timer.nsecsElapsed())/1e6;
    timer.restart();for(const auto &path:paths)checksum+=QFileInfo(path).lastModified(QTimeZone::UTC).toMSecsSinceEpoch();result["qt_last_modified_utc_ms"]=double(timer.nsecsElapsed())/1e6;
    timer.restart();for(const auto &path:paths)checksum+=physicalIdentity(path).size();result["physical_identity_ms"]=double(timer.nsecsElapsed())/1e6;
#ifdef Q_OS_UNIX
    int found=0;timer.restart();for(const auto &path:paths){struct stat info{};if(::stat(QFile::encodeName(path).constData(),&info)==0){++found;checksum+=info.st_size;}}
    result["posix_stat_with_encoding_ms"]=double(timer.nsecsElapsed())/1e6;require(found==paths.size(),"POSIX stat failed");
#endif
    result["probe_checksum"]=QString::number(checksum);return result;
}
QJsonObject scanRound(const QString &root,bool indexed){
    QTemporaryDir storage;require(storage.isValid(),"Cannot create temporary database directory");
    std::unique_ptr<Catalog> catalog;if(indexed){catalog=std::make_unique<Catalog>(storage.filePath("db"));require(catalog->open(),catalog->error());}
    ScanService scanner;QEventLoop loop;QElapsedTimer wall;QTimer timeout;timeout.setSingleShot(true);timeout.setInterval(60000);
    QString error;int count=0,batches=0;bool canceled=false;qint64 upsertNs=0,wallNs=0;
    if(catalog)QObject::connect(catalog.get(),&Catalog::failure,&loop,[&](const QString &message){error=message;});
    QObject::connect(&scanner,&ScanService::batch,&loop,[&](const Entries &entries){
        count+=entries.size();++batches;if(entries.size()>64)error="Scanner batch exceeds 64";
        if(catalog){QElapsedTimer timer;timer.start();catalog->upsert(entries);upsertNs+=timer.nsecsElapsed();}
    });
    QObject::connect(&scanner,&ScanService::unavailableBatch,&loop,[&](const QStringList &,const QString &,const QString &message){error=message;});
    QObject::connect(&scanner,&ScanService::finished,&loop,[&](bool stopped){wallNs=wall.nsecsElapsed();canceled=stopped;loop.quit();});
    QObject::connect(&timeout,&QTimer::timeout,&loop,[&]{error="Scan timed out";scanner.cancel();});
    wall.start();timeout.start();scanner.start({root},{},{});loop.exec();timeout.stop();
    require(error.isEmpty()&&!canceled&&count==Files,"Scan failed or returned wrong count: "+error);
    if(catalog)require(catalog->entries().size()==Files,"Catalog row count mismatch");
    return {{"wall_ms",double(wallNs)/1e6},{"upsert_ms",double(upsertNs)/1e6},{"files",count},{"batches",batches}};
}
QJsonObject decodeRound(const QString &path,const QSize &size,bool full,std::shared_ptr<FloatImage> *retained=nullptr){
    QTemporaryDir storage;require(storage.isValid(),"Cannot create temporary cache directory");
    DecodeService decoder(storage.filePath("cache"));QEventLoop loop;QElapsedTimer wall;DecodeResult result;qint64 ns=0;
    Entry entry;entry.path=normalizedPath(path);entry.version=fileVersion(entry.path);entry.size=QFileInfo(path).size();
    QObject::connect(&decoder,&DecodeService::ready,&loop,[&](const DecodeResult &value){ns=wall.nsecsElapsed();result=value;loop.quit();});
    require(!QFileInfo::exists(decoder.thumbnailPath(entry)),"Thumbnail cache is not fresh");
    wall.start();if(full)decoder.requestFull(entry);else decoder.request(entry);loop.exec();
    require(result.error.isEmpty(),"Decode failed: "+result.code+" "+result.error);
    if(full){require(result.image&&result.image->width==size.width()&&result.image->height==size.height()&&result.image->pixels.size()==qint64(size.width())*size.height()*4,"Full image dimensions mismatch");if(retained)*retained=result.image;}
    else {QImage png(decoder.thumbnailPath(entry));const double scale=std::min(1.,384./std::max(size.width(),size.height()));require(!png.isNull()&&png.width()==int(std::ceil(size.width()*scale))&&png.height()==int(std::ceil(size.height()*scale)),"Thumbnail PNG dimensions mismatch");}
    require(decoder.isIdle(),"Decoder still active after result");
    return {{"wall_ms",double(ns)/1e6}};
}
QJsonObject workerRound(const QString &path,const QSize &size,bool full){
    QTemporaryDir storage;require(storage.isValid(),"Cannot create worker temporary directory");
    const auto request=storage.filePath("request.json"),response=storage.filePath("response.json");
    writeFixture(request,QJsonDocument(QJsonObject{{"path",path},{"version",fileVersion(path)},{"full",full},{"edge",384}}).toJson());
    QProcess worker;QElapsedTimer timer;timer.start();worker.start(QCoreApplication::applicationFilePath(),{"--decode",request,response});
    if(!worker.waitForFinished(120000)){worker.kill();worker.waitForFinished(3000);require(false,"Worker timed out");}
    const auto elapsed=timer.nsecsElapsed();const double scale=full?1.:std::min(1.,384./std::max(size.width(),size.height()));const QSize outputSize(int(std::ceil(size.width()*scale)),int(std::ceil(size.height()*scale)));require(worker.exitStatus()==QProcess::NormalExit&&worker.exitCode()==0,"Worker process failed: "+QString::fromUtf8(worker.readAllStandardError()));
    QFile file(response);require(file.open(QIODevice::ReadOnly),"Worker response missing");const auto result=QJsonDocument::fromJson(file.readAll()).object();
    require(result["error"].toString().isEmpty()&&result["width"].toInt()==outputSize.width()&&result["height"].toInt()==outputSize.height()&&QFileInfo(response+".float").size()==qint64(outputSize.width())*outputSize.height()*16,"Worker output invalid: "+result["error"].toString());
    require(result["timing"].isObject(),"Worker timing missing");return {{"wall_ms",double(elapsed)/1e6},{"timing",result["timing"]}};
}
}
int main(int argc,char **argv){
    if(argc==4&&QByteArray(argv[1])=="--decode"){QCoreApplication app(argc,argv);return runWorker(app.arguments()[2],app.arguments()[3]);}
    QApplication app(argc,argv);
    try {
        require(argc>=2,"Usage: hdr_pipeline_benchmark FIXTURE_DIRECTORY [--metadata-only] [--tone-map] [--image EXISTING_IMAGE]");
        bool toneMapRequested=false,metadataOnly=false;QString existingImage;
        for(int i=2;i<argc;++i){const auto arg=app.arguments()[i];if(arg=="--metadata-only")metadataOnly=true;else if(arg=="--tone-map")toneMapRequested=true;else if(arg=="--image"&&i+1<argc)existingImage=QFileInfo(app.arguments()[++i]).absoluteFilePath();else require(false,"Unknown/incomplete option: "+arg);}
        if(!existingImage.isEmpty())require(QFileInfo(existingImage).isFile(),"Existing image is unavailable");
        const auto root=QDir(app.arguments()[1]).absoluteFilePath("pipeline-fixtures-v1");
        const auto marker=root+"/.pipeline-fixtures";
        require(!QFileInfo(root).isSymLink()&&!QFileInfo(root).isJunction(),"Fixture directory must not be a link");
        require(!QFileInfo::exists(root)||QFileInfo::exists(marker)||QDir(root).entryList(QDir::AllEntries|QDir::NoDotAndDotDot|QDir::Hidden).isEmpty(),"Refusing an unmarked nonempty fixture directory");
        require(QDir().mkpath(root+"/scan"),"Cannot create fixture directory");writeFixture(marker,"HDRShelf deterministic pipeline fixtures v1\n");
        const auto exr=root+"/deterministic-4k.exr",hdr=root+"/deterministic-4k.hdr",exr8k=root+"/deterministic-8k.exr";if(existingImage.isEmpty()&&!metadataOnly){imageFixture(exr,true);imageFixture(hdr,false);imageFixture(exr8k,true,8192,4096);}
        const QByteArray tiny="#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 1 +X 1\n"+QByteArray::fromHex("80808081");
        QStringList scanPaths;
        for(int directory=0;directory<100;++directory){const auto child=root+QString("/scan/%1").arg(directory,3,10,QChar('0'));require(QDir().mkpath(child),"Cannot create scan subdirectory");for(int file=0;file<100;++file){const auto path=child+QString("/%1.hdr").arg(file,3,10,QChar('0'));writeFixture(path,tiny);scanPaths<<path;}}
        QJsonObject report{{"fixture_version",1},{"fixture_root",root},{"system",QSysInfo::prettyProductName()},{"qt",qVersion()},{"width",Width},{"height",Height},{"scan_files",Files},{"warmup_runs",1},{"measured_runs",5},{"filesystem_cache","OS cache is not flushed"},
            {"fixture_bytes",QJsonObject{{"exr",QFileInfo(exr).size()},{"hdr",QFileInfo(hdr).size()},{"exr_8k",QFileInfo(exr8k).size()},{"scan_total",qint64(tiny.size())*Files}}}};
        QJsonArray metadata;for(int round=0;round<Runs;++round){auto result=metadataRound(scanPaths);result["round"]=round;result["warmup"]=round==0;metadata.append(result);}report["metadata_separate_passes"]=metadata;
        if(metadataOnly){const auto json=QJsonDocument(report).toJson();require(std::fwrite(json.constData(),1,size_t(json.size()),stdout)==size_t(json.size()),"Cannot write JSON report");return 0;}
        QJsonArray scan,index;
        for(int round=0;round<Runs;++round){for(bool indexed:{false,true}){auto value=scanRound(root+"/scan",indexed);value["round"]=round;value["warmup"]=round==0;(indexed?index:scan).append(value);}}
        report["scan_only"]=scan;report["scan_catalog"]=index;
        QJsonArray images;
        const QStringList paths=existingImage.isEmpty()?QStringList{exr,hdr,exr8k}:QStringList{existingImage};
        for(const auto &path:paths){
            auto input=OIIO::ImageInput::open(path.toStdString());require(bool(input),"Cannot inspect image: "+path);const QSize size(input->spec().width,input->spec().height);require(input->close(),"Cannot close image");
            QJsonArray thumbnail,full,worker,workerThumbnail,tone;std::shared_ptr<FloatImage> image;
            for(int round=0;round<Runs;++round){auto record=[&](QJsonArray &output,QJsonObject value){value["round"]=round;value["warmup"]=round==0;output.append(value);};
                record(thumbnail,decodeRound(path,size,false));record(full,decodeRound(path,size,true,toneMapRequested?&image:nullptr));record(worker,workerRound(path,size,true));record(workerThumbnail,workerRound(path,size,false));
            }
            if(image)for(int round=0;round<Runs;++round){QElapsedTimer timer;timer.start();const auto mapped=toneMap(*image,0,true);const auto ns=timer.nsecsElapsed();require(mapped.size()==size,"Tone map dimensions mismatch");tone.append(QJsonObject{{"round",round},{"warmup",round==0},{"wall_ms",double(ns)/1e6}});}
            QJsonObject item{{"path",path},{"bytes",QFileInfo(path).size()},{"width",size.width()},{"height",size.height()},{"thumbnail",thumbnail},{"full",full},{"worker_full",worker},{"worker_thumbnail",workerThumbnail}};if(!tone.isEmpty())item["tone_map"]=tone;images.append(item);
        }
        report["decode_images"]=images;
        const auto json=QJsonDocument(report).toJson();require(std::fwrite(json.constData(),1,size_t(json.size()),stdout)==size_t(json.size()),"Cannot write JSON report");return 0;
    }catch(const std::exception &error){std::fprintf(stderr,"Pipeline benchmark failed: %s\n",error.what());return 1;}
}
