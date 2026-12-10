#include "worker.h"
#include "scan.h"
#include "types.h"
#include <OpenImageIO/imageio.h>
#include <QJsonDocument>
#include <QJsonArray>
#include <QFile>
#include <QSaveFile>
#include <QColorSpace>
#include <QColorTransform>
#include <QRgbaFloat>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QTemporaryDir>
#include <QLockFile>
#include <QFileInfo>
#include <QProcess>
#include <QCoreApplication>
#include <QThread>
#include <QTimeZone>
#include <cmath>
#include <algorithm>
#ifdef Q_OS_WIN
#include <windows.h>
#else
#include <sys/resource.h>
#endif
namespace hdr {
namespace {
struct DecodeError { QString code, message; QJsonObject metadata; };
[[noreturn]] void fail(const QString &code,const QString &message,const QJsonObject &metadata={}) { throw DecodeError{code,message,metadata}; }
void checkSourceVersion(const QJsonObject &request,const QString &message) {
    const auto path=request["path"].toString(),version=fileVersion(path);
    if(version.isEmpty()) {
        for(const auto &value:request["managedRoots"].toArray()) {
            const auto root=value.toString();
            if(!root.isEmpty()&&!QFileInfo(root).isDir())fail("offline","位置不可用，请重新连接后重试");
        }
        fail("missing","文件已丢失或无法访问");
    }
    if(version!=request["version"].toString()) {
        const QFileInfo info(path);
        fail("changed",message,{{"sourceVersion",version},{"sourceSize",info.size()},
                               {"sourceModified",info.lastModified(QTimeZone::UTC).toMSecsSinceEpoch()}});
    }
}
QJsonObject decode(const QJsonObject &req, const QString &output) {
    QElapsedTimer totalTimer;totalTimer.start();
    qint64 readNs=0,convertNs=0,writeNs=0;
    const QString path=req["path"].toString();
    checkSourceVersion(req,"文件已变化，请重新打开预览");
    QFile probe(path);
    if(!probe.open(QIODevice::ReadOnly)) fail("permission","无法读取文件："+probe.errorString());
    auto magic=probe.read(16); probe.close();
    bool exr=magic.startsWith(QByteArray::fromHex("762f3101"));
    bool hdr=magic.startsWith("#?RADIANCE") || magic.startsWith("#?RGBE");
    if(!exr && !hdr) fail("corrupt","文件头不是受支持的 Radiance HDR 或 OpenEXR");
    const bool full=req["full"].toBool(false);
    // One full preview has its own disposable worker; thumbnail workers share
    // the CPU budget across four concurrent processes.
    OIIO::attribute("threads",full?std::clamp(QThread::idealThreadCount(),2,32):std::clamp(QThread::idealThreadCount()/4,2,8));
    OIIO::ImageSpec config; config.attribute("oiio:UnassociatedAlpha",1);
    auto input=OIIO::ImageInput::open(path.toUtf8().toStdString(),&config);
    if(!input) fail("corrupt",QString::fromStdString(OIIO::geterror()));
    auto spec=input->spec();
    if(spec.deep || spec.depth!=1) fail("unsupported","暂不支持 Deep 或体积 EXR");
    if(input->seek_subimage(1,0)) fail("unsupported","暂不支持多 part EXR");
    if(!input->seek_subimage(0,0)) fail("corrupt","无法读取第一个图像部分");
    if(spec.width<=0 || spec.height<=0 || spec.width>131072 || spec.height>131072 || qint64(spec.width)*spec.height>1073741824LL || spec.nchannels<1 || spec.nchannels>4)
        fail("unsupported","图像尺寸、通道数或结构超出首版支持范围");
    int r=-1,g=-1,b=-1,a=-1;
    for(int c=0;c<spec.nchannels;++c) {
        const auto &n=spec.channelnames[c];
        if(n=="R") r=c; else if(n=="G") g=c; else if(n=="B") b=c; else if(n=="A") a=c;
    }
    if(spec.nchannels==1) { r=g=b=0; a=-1; }
    else if(r<0 || g<0 || b<0 || (spec.nchannels==4 && a<0)) fail("unsupported","暂不支持多层或非 RGB 通道布局");
    const bool associatedAlpha=a>=0 && spec.get_int_attribute("oiio:UnassociatedAlpha",0)==0;
    QString color="按线性 sRGB / Rec.709 处理（未提供色度信息）";
    QColorSpace source=QColorSpace(QColorSpace::SRgbLinear);
    bool convert=false;
    auto chroma=spec.find_attribute("chromaticities");
    if(chroma && chroma->type().basetype==OIIO::TypeDesc::FLOAT && chroma->type().size()==8*sizeof(float)) {
        const auto *v=static_cast<const float *>(chroma->data());
        source=QColorSpace(QPointF(v[6],v[7]),QPointF(v[0],v[1]),QPointF(v[2],v[3]),QPointF(v[4],v[5]),QColorSpace::TransferFunction::Linear);
        if(!source.isValid()) fail("unsupported","无效的色度信息，无法转换到显示空间");
        convert=true; color="已按文件色度信息转换到线性 sRGB / Rec.709";
    }
    auto transform=source.transformationToColorSpace(QColorSpace(QColorSpace::SRgbLinear));
    QJsonObject meta{{"width",spec.width},{"height",spec.height},{"channels",spec.nchannels},{"color",color},
        {"x",spec.x},{"y",spec.y},{"fullX",spec.full_x},{"fullY",spec.full_y},{"fullWidth",spec.full_width},{"fullHeight",spec.full_height},
        {"format",exr?"exr":"hdr"}};
    QJsonArray names; for(const auto &n:spec.channelnames) names.append(QString::fromStdString(n)); meta["channelNames"]=names;
    if(full && (spec.width>65536 || spec.height>65536 || qint64(spec.width)*spec.height>1073741824LL))
        fail("memory","完整原图超过 65536 像素边长或 16 GiB 浮点数据限制");
    QRect region(0,0,spec.width,spec.height);
    auto area=req["region"].toArray();
    if(!full && area.size()==4) region=region.intersected(QRect(area[0].toInt(),area[1].toInt(),area[2].toInt(),area[3].toInt()));
    if(region.isEmpty()) fail("unsupported","预览区域为空");
    int edge=std::clamp(req["edge"].toInt(384),64,2048);
    double scale=full?1.:std::min(1.,double(edge)/std::max(region.width(),region.height()));
    int w=std::max(1,int(std::ceil(region.width()*scale))), h=std::max(1,int(std::ceil(region.height()*scale)));
    // Area binning preserves tiny, bright HDR light sources in reduced previews.
    QVector<double> accum(full?0:qint64(w)*h*4,0.); QVector<quint32> counts(full?0:qint64(w)*h,0);
    QSaveFile fullOutput(output+".float");
    if(full && !fullOutput.open(QIODevice::WriteOnly)) fail("io","无法创建完整原图临时数据");
    QVector<int> xBins(region.width());
    for(int x=0;x<region.width();++x) xBins[x]=std::min(w-1,int(qint64(x)*w/region.width()));
    QVector<float> fullBlock;
    auto consume=[&](const float *pixels,int bx,int by,int bw,int bh) {
        QElapsedTimer stageTimer;stageTimer.start();
        int x0=std::max(bx,region.x()),x1=std::min(bx+bw,region.x()+region.width());
        int y0=std::max(by,region.y()),y1=std::min(by+bh,region.y()+region.height());
        if(full)fullBlock.resizeForOverwrite(qint64(x1-x0)*(y1-y0)*4);
        float *fullPixels=fullBlock.data();
        if(full&&spec.nchannels==3&&r==0&&g==1&&b==2&&a<0&&!convert) {
            float *dst=fullPixels;
            for(int y=y0;y<y1;++y) {
                const float *src=pixels+(qint64(y-by)*bw+x0-bx)*3;
                for(int x=x0;x<x1;++x,src+=3,dst+=4) {
                    dst[0]=std::isfinite(src[0])?src[0]:0.f;
                    dst[1]=std::isfinite(src[1])?src[1]:0.f;
                    dst[2]=std::isfinite(src[2])?src[2]:0.f;
                    dst[3]=1.f;
                }
            }
        } else for(int y=y0;y<y1;++y) {
          const auto oy=std::min(h-1,int(qint64(y-region.y())*h/region.height()));
          for(int x=x0;x<x1;++x) {
            auto p=pixels+(qint64(y-by)*bw+x-bx)*spec.nchannels;
            float rr=p[r],gg=p[g],bb=p[b],aa=a>=0?p[a]:1.f;
            auto clean=[](float v){return std::isfinite(v)?v:0.f;};
            rr=clean(rr); gg=clean(gg); bb=clean(bb); aa=std::clamp(clean(aa),0.f,1.f);
            if(associatedAlpha && aa>0) { rr/=aa; gg/=aa; bb/=aa; }
            if(convert) { auto t=transform.map(QRgbaFloat32::fromRgba(rr,gg,bb,aa)); rr=t.red(); gg=t.green(); bb=t.blue(); }
            if(full) {
                const auto i=(qint64(y-y0)*(x1-x0)+x-x0)*4;
                fullPixels[i]=aa>0?clean(rr):0; fullPixels[i+1]=aa>0?clean(gg):0; fullPixels[i+2]=aa>0?clean(bb):0; fullPixels[i+3]=aa;
                continue;
            }
            auto ox=xBins[x-region.x()];
            auto i=qint64(oy)*w+ox;
            accum[i*4]+=rr*aa; accum[i*4+1]+=gg*aa; accum[i*4+2]+=bb*aa; accum[i*4+3]+=aa; ++counts[i];
          }
        }
        convertNs+=stageTimer.nsecsElapsed();
        if(full) {
            stageTimer.restart();
            // Write complete strips at once. Partial-width tile groups still
            // retain their exact row positions in the original-size image.
            const qint64 rowBytes=qint64(x1-x0)*16;
            if(x0==0 && x1==w) {
                const qint64 bytes=rowBytes*(y1-y0);
                if(!fullOutput.seek(qint64(y0)*w*16) || fullOutput.write(reinterpret_cast<const char *>(fullPixels),bytes)!=bytes)
                    fail("io","无法写入完整原图临时数据，请检查可用磁盘空间");
            } else for(int y=y0;y<y1;++y) {
                if(!fullOutput.seek((qint64(y)*w+x0)*16) || fullOutput.write(reinterpret_cast<const char *>(fullPixels)+qint64(y-y0)*rowBytes,rowBytes)!=rowBytes)
                    fail("io","无法写入完整原图临时数据，请检查可用磁盘空间");
            }
            writeNs+=stageTimer.nsecsElapsed();
        }
    };
    const qint64 readBudget=(full?64LL:16LL)*1024*1024;
    QVector<float> pixels;
    if(spec.tile_width>0) {
        int tw=spec.tile_width,th=spec.tile_height;
        if(th<=0 || qint64(tw)*th*spec.nchannels*4>128LL*1024*1024) fail("memory","单个图像块超过 128 MB 限制");
        // Batch adjacent tiles so OpenEXR can decompress them in parallel and full
        // previews write contiguous rows instead of one small write per tile.
        const qint64 tileBytes=qint64(tw)*th*spec.nchannels*4;
        const int groupWidth=int(std::min<qint64>(spec.width/tw+1,std::max<qint64>(1,readBudget/tileBytes)))*tw;
        for(int y=(region.y()/th)*th;y<region.y()+region.height();y+=th) {
            for(int x=(region.x()/tw)*tw;x<region.x()+region.width();x+=groupWidth) {
                int bw=std::min(groupWidth,spec.width-x),bh=std::min(th,spec.height-y);
                pixels.resizeForOverwrite(qint64(bw)*bh*spec.nchannels);
                QElapsedTimer readTimer;readTimer.start();
                if(!input->read_tiles(0,0,spec.x+x,spec.x+x+bw,spec.y+y,spec.y+y+bh,spec.z,spec.z+1,0,spec.nchannels,OIIO::TypeDesc::FLOAT,pixels.data()))
                    fail("corrupt",QString::fromStdString(input->geterror()));
                readNs+=readTimer.nsecsElapsed();
                consume(pixels.data(),x,y,bw,bh);
            }
        }
    } else {
        const int rows=std::max(1,std::min(full?512:128,int(readBudget/(qint64(spec.width)*spec.nchannels*4))));
        for(int y=region.y();y<region.y()+region.height();y+=rows) {
            int n=std::min(rows,region.y()+region.height()-y);
            pixels.resizeForOverwrite(qint64(spec.width)*n*spec.nchannels);
            QElapsedTimer readTimer;readTimer.start();
            if(!input->read_scanlines(0,0,spec.y+y,spec.y+y+n,spec.z,0,spec.nchannels,OIIO::TypeDesc::FLOAT,pixels.data()))
                fail("corrupt",QString::fromStdString(input->geterror()));
            readNs+=readTimer.nsecsElapsed();
            consume(pixels.data(),0,y,spec.width,n);
        }
    }
    input->close();
    if(full) {
        QElapsedTimer commitTimer;commitTimer.start();
        if(!fullOutput.commit()) fail("io","无法保存完整原图临时数据");
        writeNs+=commitTimer.nsecsElapsed();
        checkSourceVersion(req,"解码期间文件发生变化");
        const QJsonObject timing{{"totalMs",totalTimer.elapsed()},{"readMs",readNs/1000000.},{"convertMs",convertNs/1000000.},{"writeMs",writeNs/1000000.}};
        return {{"metadata",meta},{"timing",timing},{"width",w},{"height",h},{"region",QJsonArray{0,0,w,h}}};
    }
    QElapsedTimer stageTimer;stageTimer.start();
    QVector<float> result(qint64(w)*h*4);
    for(qint64 i=0;i<qint64(w)*h;++i) {
        double alpha=accum[i*4+3];
        for(int c=0;c<3;++c) result[i*4+c]=alpha>0?float(accum[i*4+c]/alpha):0.f;
        result[i*4+3]=counts[i]?float(alpha/counts[i]):0.f;
    }
    convertNs+=stageTimer.nsecsElapsed();
    stageTimer.restart();
    QSaveFile out(output+".float");
    qint64 bytes=qint64(result.size())*qint64(sizeof(float));
    if(!out.open(QIODevice::WriteOnly) || out.write(reinterpret_cast<const char *>(result.constData()),bytes)!=bytes || !out.commit()) fail("io","无法写入临时预览数据");
    writeNs+=stageTimer.nsecsElapsed();
    checkSourceVersion(req,"解码期间文件发生变化");
    const QJsonObject timing{{"totalMs",totalTimer.elapsed()},{"readMs",readNs/1000000.},{"convertMs",convertNs/1000000.},{"writeMs",writeNs/1000000.}};
    return {{"metadata",meta},{"timing",timing},{"width",w},{"height",h},{"region",QJsonArray{region.x(),region.y(),region.width(),region.height()}}};
}
}
namespace {
void applyMemoryLimit(bool full) {
#ifdef Q_OS_WIN
    HANDLE job=CreateJobObjectW(nullptr,nullptr);
    if(job) {
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION info{};
        info.BasicLimitInformation.LimitFlags=JOB_OBJECT_LIMIT_PROCESS_MEMORY;
        info.ProcessMemoryLimit=(full?16ULL:2ULL)*1024*1024*1024;
        if(!SetInformationJobObject(job,JobObjectExtendedLimitInformation,&info,sizeof(info)) || !AssignProcessToJobObject(job,GetCurrentProcess())) {
            CloseHandle(job); job=nullptr;
        }
    }
#else
    // Limits apply only to this disposable decoder, never the GUI process.
    const rlim_t budget=(full?8ULL:2ULL)*1024*1024*1024;
    struct rlimit limit{budget,budget};
    setrlimit(RLIMIT_DATA,&limit);
#endif
}
}
int runWorker(const QString &request,const QString &response) {
    QJsonObject result;
    std::unique_ptr<QLockFile> jobLock;
    try {
        QFile f(request); if(!f.open(QIODevice::ReadOnly)) fail("io","无法读取解码请求");
        auto req=QJsonDocument::fromJson(f.readAll()).object();
        if(req["managedJob"].toBool()) {
            const auto lockPath=QFileInfo(request).absolutePath()+".worker.lock";
            const QFileInfo lock(lockPath);
            if(lock.isSymLink()||lock.isJunction()||(lock.exists()&&!lock.isFile()))return 2;
            jobLock=std::make_unique<QLockFile>(lockPath);jobLock->setStaleLockTime(0);
            if(!jobLock->tryLock(0)||!QFileInfo::exists(request))return 2;
        }
        applyMemoryLimit(req["full"].toBool(false));
        result=decode(req,response);
    } catch(const DecodeError &e) { result={{"code",e.code},{"error",e.message},{"metadata",e.metadata}}; }
      catch(const std::bad_alloc &) { result={{"code","memory"},{"error","图像超过解码内存限制"}}; }
      catch(const std::exception &e) { result={{"code","corrupt"},{"error",QString::fromUtf8(e.what())}}; }
    QSaveFile out(response);
    if(!out.open(QIODevice::WriteOnly)) return 2;
    out.write(QJsonDocument(result).toJson(QJsonDocument::Compact));
    return out.commit()?0:2;
}
int runPackagedSelfTest() {
    QTemporaryDir directory;
    if(!directory.isValid()) return 10;
    for(const QString &format:QStringList{"hdr","exr"}) {
        const QString path=directory.filePath("probe."+format);
        OIIO::ImageSpec spec(8,4,3,OIIO::TypeDesc::HALF);
        auto out=OIIO::ImageOutput::create(path.toUtf8().toStdString());
        if(!out || !out->open(path.toUtf8().toStdString(),spec)) return 11;
        QVector<float> values(8*4*3,.5f);
        if(!out->write_image(OIIO::TypeDesc::FLOAT,values.constData()) || !out->close()) return 12;
        const QString request=directory.filePath("request.json"),response=directory.filePath("response.json");
        QFile file(request);
        if(!file.open(QIODevice::WriteOnly)) return 13;
        file.write(QJsonDocument(QJsonObject{{"path",path},{"version",fileVersion(path)},{"edge",64}}).toJson());file.close();
        QProcess child;child.start(QCoreApplication::applicationFilePath(),{"--decode",request,response});
        if(!child.waitForStarted(10000) || !child.waitForFinished(20000)) {child.kill();child.waitForFinished(3000);return 14;}
        if(child.exitStatus()!=QProcess::NormalExit || child.exitCode()!=0) return 15;
        QFile result(response);if(!result.open(QIODevice::ReadOnly)) return 16;
        auto decoded=QJsonDocument::fromJson(result.readAll()).object();
        if(!decoded["error"].toString().isEmpty() || decoded["width"].toInt()!=8 || decoded["height"].toInt()!=4) return 17;
        QFile floats(response+".float");if(!floats.open(QIODevice::ReadOnly)||floats.size()!=8*4*4*4) return 18;
        float pixel[4]{};if(floats.read(reinterpret_cast<char *>(pixel),sizeof(pixel))!=sizeof(pixel)) return 19;
        if(std::abs(pixel[0]-.5f)>.005f || std::abs(pixel[3]-1.f)>.005f) return 20;
    }
    // Exercise the scanner's redirected stdin/stdout on the packaged GUI binary.
    ScanService::setWorkerExecutable(QCoreApplication::applicationFilePath());
    ScanService scanner;
    scanner.setWorkerTimeout(10000);
    QEventLoop loop;
    QStringList formats;
    bool done=false,failed=true;
    QObject::connect(&scanner,&ScanService::batch,&loop,[&](const Entries &entries){
        for(const auto &entry:entries)if(!entry.version.isEmpty())formats.append(entry.format);
    });
    QObject::connect(&scanner,&ScanService::finished,&loop,[&](bool canceled){
        done=true;failed=canceled;loop.quit();
    });
    scanner.start({directory.path()},{},{});
    if(!done)loop.exec();
    formats.sort();
    if(failed||formats!=QStringList{"exr","hdr"})return 21;
    return 0;
}

}
